// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#include "TidalClient.hxx"
#include "event/Call.hxx"
#include "util/Domain.hxx"
#include "Log.hxx"

#include <cassert>

static constexpr Domain tidal_domain("tidal");

/**
 * After a failed refresh, wait this long before trying again.
 */
static constexpr std::chrono::seconds REFRESH_RETRY_DELAY{30};

TidalClient::TidalClient(EventLoop &event_loop,
			 std::string_view _base_url, std::string_view _auth_url,
			 std::string_view _image_url,
			 std::string_view _audio_quality,
			 AllocatedPath &&_session_path,
			 TidalSession &&_session)
	:base_url(_base_url), auth_url(_auth_url), image_url(_image_url),
	 audio_quality(_audio_quality),
	 session_path(std::move(_session_path)),
	 curl(event_loop),
	 defer_handlers(event_loop, BIND_THIS_METHOD(OnDeferredHandlers)),
	 session(std::move(_session))
{
}

TidalClient::~TidalClient() noexcept
{
	assert(handlers.empty());

	BlockingCall(GetEventLoop(), [this]{
		defer_handlers.Cancel();
		refresh_request.reset();
	});
}

void
TidalClient::AddSessionHandler(TidalSessionHandler &h) noexcept
{
	{
		const std::lock_guard protect{mutex};
		assert(!h.is_linked());
		handlers.push_back(h);
	}

	defer_handlers.Schedule();
}

void
TidalClient::RemoveSessionHandler(TidalSessionHandler &h) noexcept
{
	const std::lock_guard protect{mutex};
	if (h.is_linked())
		h.unlink();
}

const TidalSession &
TidalClient::GetSession() const
{
	if (error)
		std::rethrow_exception(error);

	return session;
}

void
TidalClient::InvalidateAccessToken(std::string_view access_token) noexcept
{
	if (session.access_token == access_token)
		session.expires = {};
}

inline void
TidalClient::StartRefresh()
{
	assert(!refresh_request);

	LogDebug(tidal_domain, "Refreshing the access token");

	TidalRefreshHandler &handler = *this;
	refresh_request = std::make_unique<TidalRefreshRequest>(*curl,
								auth_url.c_str(),
								session,
								handler);

	try {
		refresh_request->Start();
	} catch (...) {
		refresh_request.reset();
		throw;
	}
}

void
TidalClient::SetError(std::exception_ptr _error) noexcept
{
	error = std::move(_error);
	retry_after = std::chrono::steady_clock::now() + REFRESH_RETRY_DELAY;
}

void
TidalClient::InvokeHandlers() noexcept
{
	while (true) {
		TidalSessionHandler *h;

		{
			const std::lock_guard protect{mutex};
			if (handlers.empty())
				return;

			h = &handlers.pop_front();
		}

		/* no lock needed here: handlers are only removed in
		   this thread */
		h->OnTidalSession();
	}
}

void
TidalClient::OnDeferredHandlers() noexcept
{
	if (refresh_request)
		/* will call InvokeHandlers() when finished */
		return;

	if (!session.IsFresh(std::chrono::system_clock::now()) &&
	    (!error || std::chrono::steady_clock::now() >= retry_after)) {
		error = {};

		try {
			StartRefresh();
			return;
		} catch (...) {
			SetError(std::current_exception());
		}
	}

	InvokeHandlers();
}

void
TidalClient::OnTidalRefreshSuccess(std::string_view json) noexcept
{
	try {
		session.ApplyRefreshResponse(json,
					     std::chrono::system_clock::now());
	} catch (...) {
		OnTidalRefreshError(std::current_exception());
		return;
	}

	/* this frees the "json" parameter */
	refresh_request.reset();

	try {
		SaveTidalSession(session_path, session);
	} catch (...) {
		/* keep going with the session in memory, but after a
		   restart, the old refresh token may be rejected */
		LogError(std::current_exception(),
			 "Failed to save the Tidal session");
	}

	InvokeHandlers();
}

void
TidalClient::OnTidalRefreshError(std::exception_ptr _error) noexcept
{
	refresh_request.reset();
	SetError(std::move(_error));
	InvokeHandlers();
}
