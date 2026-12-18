// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#include "PlaylistWrite.hxx"
#include "Cache.hxx"
#include "Limits.hxx"
#include "input/plugins/TidalError.hxx"

#include <fmt/format.h>
#include <nlohmann/json.hpp>

#include <cassert>
#include <stdexcept>

using std::string_view_literals::operator""sv;

static constexpr unsigned MAX_REJECTED = 6;
static constexpr std::chrono::milliseconds RETRY_INTERVAL{250};

[[gnu::pure]]
static bool
IsPreconditionFailed(const std::exception_ptr &error) noexcept
{
	try {
		std::rethrow_exception(error);
	} catch (const TidalError &e) {
		return e.GetStatus() == 412;
	} catch (...) {
		return false;
	}
}

TidalPlaylistWrite::TidalPlaylistWrite(EventLoop &_event_loop, TidalClient &_client,
				       std::shared_ptr<TidalResponseCache> _cache,
				       TidalPlaylistModified &&_modified,
				       std::string_view _id, std::string_view _etag,
				       std::vector<TidalWriteStep> &&_steps) noexcept
	:event_loop(_event_loop), client(_client), cache(std::move(_cache)),
	 modified(std::move(_modified)),
	 id(_id), current_etag(_etag), steps(std::move(_steps)),
	 retry_timer(_event_loop, BIND_THIS_METHOD(Next))
{
	assert(!steps.empty());
}

TidalPlaylistWrite::~TidalPlaylistWrite() noexcept
{
	if (running) {
		/* canceled: we don't know whether the last request was
		   handled by the server */
		retry_timer.Cancel();
		fetch.reset();
		Invalidate();
	}
}

void
TidalPlaylistWrite::Start(Callback _callback) noexcept
{
	callback = _callback;
	running = true;
	Next();
}

bool
TidalPlaylistWrite::Finish()
{
	assert(!running);

	if (error)
		std::rethrow_exception(error);

	return true;
}

void
TidalPlaylistWrite::Submit(TidalRequestSpec &&spec,
			   BoundMethod<void() noexcept> _callback) noexcept
{
	std::vector<TidalRequestSpec> specs;
	specs.emplace_back(std::move(spec));
	fetch.emplace(event_loop, client, std::move(specs), _callback);
	fetch->Start(TIDAL_FETCH_TIMEOUT);
}

void
TidalPlaylistWrite::Next() noexcept
{
	assert(next_step < steps.size());
	const auto &step = steps[next_step];

	TidalRequestSpec spec = step.spec;

	if (step.type == TidalWriteStep::Type::PLAYLIST) {
		assert(!id.empty());

		if (current_etag.empty()) {
			Submit(fmt::format("/playlists/{}"sv, id),
			       BIND_THIS_METHOD(OnEtag));
			return;
		}

		const auto i = spec.path.find("{}"sv);
		assert(i != spec.path.npos);
		spec.path.replace(i, 2, id);
		spec.if_none_match = current_etag;
		sent_etag = std::move(current_etag);
		current_etag.clear();
	}

	Submit(std::move(spec), BIND_THIS_METHOD(OnStep));
}

void
TidalPlaylistWrite::Invalidate() noexcept
{
	cache->Forget("/users/"sv);
	cache->Forget("/v2/favorites/"sv);
	if (!id.empty())
		cache->Forget(fmt::format("/playlists/{}"sv, id));

	if (modified)
		modified();
}

void
TidalPlaylistWrite::Done() noexcept
{
	running = false;
	Invalidate();

	/* this may destroy this object */
	callback();
}

void
TidalPlaylistWrite::OnEtag() noexcept
{
	auto &result = fetch->GetResults().front();

	if (result.error)
		error = std::move(result.error);
	else if (result.etag.empty())
		error = std::make_exception_ptr(std::runtime_error{"No ETag from Tidal"});
	else if (n_rejected > 0 && !cache->IsOwnVersion(id, result.etag))
		error = MakeConflictError();

	if (error) {
		Done();
		return;
	}

	current_etag = std::move(result.etag);

	if (n_rejected > 1)
		retry_timer.Schedule(RETRY_INTERVAL);
	else
		Next();
}

std::exception_ptr
TidalPlaylistWrite::MakeConflictError() const noexcept
{
	return std::make_exception_ptr(std::runtime_error{
		next_step == 0
		? "The Tidal playlist was modified meanwhile; please try again"
		: "The Tidal playlist was modified meanwhile; only some of the changes were saved"
	});
}

void
TidalPlaylistWrite::OnStep() noexcept
{
	auto &result = fetch->GetResults().front();
	const auto type = steps[next_step].type;

	if (result.error) {
		if (type != TidalWriteStep::Type::PLAYLIST ||
		    !IsPreconditionFailed(result.error))
			error = std::move(result.error);
		else if (++n_rejected < MAX_REJECTED &&
			 cache->IsOwnVersion(id, sent_etag)) {
			/* after several modifications within a short
			   time, Tidal may go back to the ETag of an
			   earlier one (but the contents are
			   correct); if the current ETag is one of
			   ours, then nobody else has modified the
			   playlist, and we can try again */
			current_etag.clear();
			Next();
			return;
		} else
			error = MakeConflictError();
	} else if (type == TidalWriteStep::Type::PLAYLIST) {
		n_rejected = 0;
		current_etag = std::move(result.etag);
		cache->AddOwnVersion(id, sent_etag);
		if (!current_etag.empty())
			cache->AddOwnVersion(id, current_etag);
	} else if (type == TidalWriteStep::Type::CREATE) {
		try {
			id = nlohmann::json::parse(result.json).at("data"sv)
				.at("uuid"sv).get<std::string>();
		} catch (...) {
			error = std::make_exception_ptr(std::runtime_error{"Malformed response from Tidal"});
		}
	}

	if (error || ++next_step == steps.size()) {
		Done();
		return;
	}

	Next();
}
