// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#include "TidalSegmentInputStream.hxx"
#include "CurlInputPlugin.hxx"
#include "TidalMp4.hxx"
#include "event/Call.hxx"
#include "lib/curl/AsyncRequest.hxx"
#include "lib/curl/Global.hxx"
#include "lib/curl/Handler.hxx"
#include "lib/fmt/RuntimeError.hxx"
#include "util/ByteSizes.hxx"
#include "util/SpanCast.hxx"

#include <fmt/format.h>

#include <algorithm>
#include <cassert>
#include <cstring>
#include <vector>

/**
 * The size of each virtual slot.
 */
static constexpr std::size_t SLOT_SIZE = 64_MiB;

/**
 * The maximum size of a segment.  There must be room for the header
 * of the "free" box.
 */
static constexpr std::size_t MAX_SEGMENT_SIZE = 32_MiB;

/**
 * Keep this number of segments in memory (the current one and those
 * after it).
 */
static constexpr std::size_t WINDOW = 3;

static constexpr unsigned MAX_ATTEMPTS = 3;

static constexpr Event::Duration RETRY_DELAY = std::chrono::seconds{1};

/**
 * A segment which is being loaded into memory.  All fields are
 * protected by the mutex of the #TidalSegmentInputStream.
 */
class TidalSegmentInputStream::Segment final : CurlResponseHandler {
	TidalSegmentInputStream &parent;

	const std::size_t number;

	Curl::AsyncRequest request;

public:
	std::string data;

	std::exception_ptr error;

	const unsigned attempt;

	bool complete = false;

	/**
	 * Is it worth trying again after the #error?
	 */
	bool retry = false;

	Segment(TidalSegmentInputStream &_parent, std::size_t _number,
		const char *url, unsigned _attempt)
		:parent(_parent), number(_number),
		 request(parent.curl, CreateConfiguredCurlEasy(url), *this),
		 attempt(_attempt) {}

	void Start() {
		request.Start();
	}

	bool IsLoading() const noexcept {
		return !complete && !error;
	}

	/**
	 * Copy data at the specified position of the slot.
	 *
	 * Throws on error.
	 *
	 * @return 0 if there is no data yet
	 */
	std::size_t Read(std::size_t position, std::span<std::byte> dest) const;

	bool IsAvailable(std::size_t position) const noexcept {
		return position < data.size() || complete ||
			(error && !retry);
	}

private:
	/* virtual methods from CurlResponseHandler */
	void OnHeaders(unsigned status, Curl::Headers &&headers) override;
	void OnData(std::span<const std::byte> src) override;
	void OnEnd() override;
	void OnError(std::exception_ptr e) noexcept override;
};

static std::size_t
CopyString(std::span<std::byte> dest, std::string_view src) noexcept
{
	const std::size_t n = std::min(dest.size(), src.size());
	std::memcpy(dest.data(), src.data(), n);
	return n;
}

std::size_t
TidalSegmentInputStream::Segment::Read(std::size_t position,
				       std::span<std::byte> dest) const
{
	if (position < data.size())
		return CopyString(dest, std::string_view{data}.substr(position));

	if (error && !retry)
		std::rethrow_exception(error);

	if (!complete)
		return 0;

	/* the rest of the slot is a "free" box */

	position -= data.size();

	const std::size_t free_size = SLOT_SIZE - data.size();
	const auto free_header = MakeMp4FreeHeader(free_size);
	if (position < free_header.size())
		return CopyString(dest, std::string_view{free_header}.substr(position));

	assert(position < free_size);
	const std::size_t n = std::min(dest.size(), free_size - position);
	std::fill_n(dest.begin(), n, std::byte{});
	return n;
}

namespace {

/**
 * The HTTP server has responded, but not with the segment; trying
 * again is pointless.
 */
class SegmentError final : public std::runtime_error {
	using std::runtime_error::runtime_error;
};

} // anonymous namespace

void
TidalSegmentInputStream::Segment::OnHeaders(unsigned status, Curl::Headers &&)
{
	if (status >= 500)
		/* may be a temporary problem */
		throw FmtRuntimeError("Status {} from Tidal", status);

	if (status != 200)
		throw SegmentError{fmt::format("Status {} from Tidal", status)};
}

void
TidalSegmentInputStream::Segment::OnData(std::span<const std::byte> src)
{
	const std::lock_guard protect{parent.mutex};

	if (data.size() + src.size() > MAX_SEGMENT_SIZE)
		throw SegmentError{"Tidal segment is too large"};

	data.append(ToStringView(src));

	if (number == parent.current)
		parent.Notify();
}

void
TidalSegmentInputStream::Segment::OnEnd()
{
	const std::lock_guard protect{parent.mutex};

	if (data.empty())
		throw SegmentError{"Empty segment from Tidal"};

	complete = true;

	if (number == 0) {
		try {
			parent.OnInitialization(data);
		} catch (...) {
			parent.SetError(std::current_exception());
		}
	} else if (number == parent.current)
		parent.Notify();

	/* load the next segment */
	parent.update_event.Schedule();
}

[[gnu::pure]]
static bool
IsSegmentError(const std::exception_ptr &e) noexcept
{
	try {
		std::rethrow_exception(e);
	} catch (const SegmentError &) {
		return true;
	} catch (...) {
		return false;
	}
}

void
TidalSegmentInputStream::Segment::OnError(std::exception_ptr e) noexcept
{
	const std::lock_guard protect{parent.mutex};

	error = std::move(e);
	retry = attempt < MAX_ATTEMPTS && !IsSegmentError(error);

	if (retry)
		parent.retry_timer.Schedule(RETRY_DELAY);
	else if (number == 0)
		parent.SetError(error);
	else if (number == parent.current)
		parent.Notify();
}

TidalSegmentInputStream::TidalSegmentInputStream(std::string_view _uri,
						 Mutex &_mutex,
						 CurlGlobal &_curl,
						 TidalDashManifest &&_manifest) noexcept
	:InputStream(_uri, _mutex),
	 curl(_curl), manifest(std::move(_manifest)),
	 update_event(curl.GetEventLoop(), BIND_THIS_METHOD(LoadSegments)),
	 retry_timer(curl.GetEventLoop(), BIND_THIS_METHOD(OnRetryTimer))
{
	assert(!manifest.segments.empty());

	update_event.Schedule();
}

TidalSegmentInputStream::~TidalSegmentInputStream() noexcept
{
	BlockingCall(update_event.GetEventLoop(), [this]{
		/* after destroying the segments, there are no more
		   callbacks which could schedule the events */
		segments.clear();
		update_event.Cancel();
		retry_timer.Cancel();
	});
}

void
TidalSegmentInputStream::Check()
{
	if (error)
		std::rethrow_exception(error);
}

inline TidalSegmentInputStream::Position
TidalSegmentInputStream::GetPosition() const noexcept
{
	assert(offset >= header.size());
	assert(offset < size);

	const offset_type position = offset - header.size();
	return {
		static_cast<std::size_t>(position / SLOT_SIZE) + 1,
		static_cast<std::size_t>(position % SLOT_SIZE),
	};
}

void
TidalSegmentInputStream::SetOffset(offset_type new_offset) noexcept
{
	offset = new_offset;

	if (offset < header.size() || offset >= size)
		return;

	if (const auto number = GetPosition().number; number != current) {
		current = number;
		update_event.Schedule();
	}
}

void
TidalSegmentInputStream::Seek(std::unique_lock<Mutex> &,
			      offset_type new_offset)
{
	assert(IsReady());

	Check();

	if (new_offset > size)
		throw std::runtime_error{"Invalid seek offset"};

	SetOffset(new_offset);
}

bool
TidalSegmentInputStream::IsEOF() const noexcept
{
	return IsReady() && offset >= size;
}

bool
TidalSegmentInputStream::IsAvailable() const noexcept
{
	if (error)
		return true;

	if (!IsReady())
		return false;

	if (offset >= size || offset < header.size())
		return true;

	const auto position = GetPosition();
	const auto i = segments.find(position.number);
	return i != segments.end() && i->second->IsAvailable(position.offset);
}

inline std::size_t
TidalSegmentInputStream::TryRead(std::span<std::byte> dest) const
{
	if (offset < header.size())
		return CopyString(dest, std::string_view{header}.substr(offset));

	const auto position = GetPosition();
	const auto i = segments.find(position.number);
	return i != segments.end()
		? i->second->Read(position.offset, dest)
		: 0;
}

std::size_t
TidalSegmentInputStream::Read(std::unique_lock<Mutex> &lock,
			      std::span<std::byte> dest)
{
	assert(!dest.empty());

	while (true) {
		Check();

		if (IsReady()) {
			if (offset >= size)
				return 0;

			if (const auto nbytes = TryRead(dest); nbytes > 0) {
				SetOffset(offset + nbytes);
				return nbytes;
			}
		}

		cond.wait(lock);
	}
}

void
TidalSegmentInputStream::Notify() noexcept
{
	cond.notify_one();

	if (IsReady())
		InvokeOnAvailable();
}

void
TidalSegmentInputStream::SetError(std::exception_ptr _error) noexcept
{
	if (error)
		return;

	error = std::move(_error);
	cond.notify_one();

	if (IsReady())
		InvokeOnAvailable();
	else
		/* the client will call Check() */
		SetReady();
}

void
TidalSegmentInputStream::OnInitialization(std::string_view data)
{
	if (IsReady())
		return;

	header = data;
	header += MakeTidalSegmentIndex(data, manifest, SLOT_SIZE);

	size = header.size() + offset_type{SLOT_SIZE} * manifest.segments.size();
	seekable = true;
	SetMimeType("audio/mp4");

	cond.notify_one();
	SetReady();
}

TidalSegmentInputStream::Segment *
TidalSegmentInputStream::AddSegment(std::size_t number, unsigned attempt) noexcept
{
	assert(!segments.contains(number));

	const auto &url = number == 0
		? manifest.initialization_url
		: manifest.segments[number - 1].url;

	try {
		auto segment = std::make_unique<Segment>(*this, number,
							 url.c_str(), attempt);
		return segments.emplace(number, std::move(segment)).first->second.get();
	} catch (...) {
		SetError(std::current_exception());
		return nullptr;
	}
}

void
TidalSegmentInputStream::StartSegments(std::span<Segment *const> list) noexcept
{
	for (auto *segment : list) {
		if (segment == nullptr)
			continue;

		try {
			segment->Start();
		} catch (...) {
			const std::lock_guard protect{mutex};
			SetError(std::current_exception());
		}
	}
}

void
TidalSegmentInputStream::LoadSegments() noexcept
{
	/* these are used after unlocking the mutex, because CURL may
	   invoke our callbacks */
	std::vector<std::unique_ptr<Segment>> discarded;
	std::vector<Segment *> added;

	{
		const std::lock_guard protect{mutex};

		const std::size_t end = std::min(current + WINDOW,
						 manifest.segments.size() + 1);

		bool loading = false;
		for (auto i = segments.begin(); i != segments.end();) {
			const bool needed = i->first == 0
				? !IsReady()
				: i->first >= current && i->first < end;
			if (needed) {
				if (i->first > 0 && i->second->IsLoading())
					loading = true;
				++i;
			} else {
				discarded.emplace_back(std::move(i->second));
				i = segments.erase(i);
			}
		}

		if (!error) {
			if (!IsReady() && !segments.contains(0))
				added.push_back(AddSegment(0, 1));

			for (std::size_t i = current; i < end; ++i) {
				if (segments.contains(i))
					continue;

				/* load only one at a time, but never
				   let the client wait */
				if (loading && i != current)
					break;

				added.push_back(AddSegment(i, 1));
				loading = true;
			}
		}
	}

	discarded.clear();
	StartSegments(added);
}

void
TidalSegmentInputStream::OnRetryTimer() noexcept
{
	std::vector<std::unique_ptr<Segment>> discarded;
	std::vector<Segment *> added;

	{
		const std::lock_guard protect{mutex};

		std::vector<std::size_t> failed;
		for (const auto &[number, segment] : segments)
			if (segment->retry)
				failed.push_back(number);

		for (const auto number : failed) {
			auto node = segments.extract(number);
			const unsigned attempt = node.mapped()->attempt + 1;
			discarded.emplace_back(std::move(node.mapped()));
			added.push_back(AddSegment(number, attempt));
		}
	}

	discarded.clear();
	StartSegments(added);
}
