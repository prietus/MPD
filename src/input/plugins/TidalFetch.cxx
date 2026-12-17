// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#include "TidalFetch.hxx"
#include "TidalClient.hxx"
#include "TidalRequest.hxx"
#include "event/Loop.hxx"
#include "thread/Cond.hxx"
#include "thread/Mutex.hxx"

#include <cassert>
#include <stdexcept>

/**
 * The maximum number of concurrent requests.
 */
static constexpr std::size_t MAX_CONCURRENT = 16;

static std::exception_ptr
MakeTimeoutError() noexcept
{
	return std::make_exception_ptr(std::runtime_error{"Timeout while waiting for Tidal"});
}

class TidalFetchItem final : TidalApiHandler {
	TidalFetchHandler &handler;
	TidalFetchResult &result;

	TidalRequest request;

public:
	TidalFetchItem(TidalFetchHandler &_handler, TidalClient &client,
		       TidalRequestSpec &&spec, TidalFetchResult &_result) noexcept
		:handler(_handler), result(_result),
		 request(client, std::move(spec), *this)
	{
		request.Start();
	}

private:
	/* virtual methods from TidalApiHandler */
	void OnTidalApiEtag(std::string_view etag) noexcept override {
		result.etag = etag;
	}

	void OnTidalApiSuccess(std::string_view json) override {
		result.json = json;
		result.finished = true;
		handler.OnTidalFetchItem();
	}

	void OnTidalApiError(std::exception_ptr error) noexcept override {
		result.error = std::move(error);
		handler.OnTidalFetchItem();
	}
};

namespace {

struct BlockingFetchHandler final : TidalFetchHandler {
	Mutex mutex;
	Cond cond;

	/**
	 * The number of requests which have been started, but have
	 * not yet finished.
	 */
	std::size_t n_pending = 0;

	void OnTidalFetchItem() noexcept override {
		const std::lock_guard protect{mutex};
		assert(n_pending > 0);
		--n_pending;
		cond.notify_one();
	}
};

} // anonymous namespace

std::vector<TidalFetchResult>
TidalFetch(TidalClient &client, std::span<const std::string> paths,
	   std::chrono::steady_clock::duration timeout)
{
	assert(!client.GetEventLoop().IsInside());

	const auto deadline = std::chrono::steady_clock::now() + timeout;

	/* never resized, because the items have references to its
	   elements */
	std::vector<TidalFetchResult> results(paths.size());

	BlockingFetchHandler handler;

	/* declared last, so pending requests are canceled before
	   everything else is destructed */
	std::vector<std::unique_ptr<TidalFetchItem>> items;
	items.reserve(paths.size());

	std::unique_lock lock{handler.mutex};

	while (items.size() < paths.size() || handler.n_pending > 0) {
		if (items.size() < paths.size() &&
		    handler.n_pending < MAX_CONCURRENT) {
			++handler.n_pending;

			const std::size_t i = items.size();
			lock.unlock();
			items.push_back(std::make_unique<TidalFetchItem>(handler, client,
									 std::string{paths[i]},
									 results[i]));
			lock.lock();
			continue;
		}

		const auto now = std::chrono::steady_clock::now();
		if (now >= deadline) {
			/* the lock must be released before canceling
			   the requests */
			lock.unlock();
			std::rethrow_exception(MakeTimeoutError());
		}

		handler.cond.wait_for(lock, deadline - now);
	}

	lock.unlock();
	return results;
}

TidalAsyncFetch::TidalAsyncFetch(EventLoop &event_loop, TidalClient &_client,
				 std::vector<TidalRequestSpec> &&_specs,
				 Callback _callback) noexcept
	:client(_client), specs(std::move(_specs)), callback(_callback),
	 item_event(event_loop, BIND_THIS_METHOD(OnItemEvent)),
	 timeout_event(event_loop, BIND_THIS_METHOD(OnTimeout)),
	 results(specs.size())
{
	assert(!specs.empty());

	items.reserve(specs.size());
}

TidalAsyncFetch::~TidalAsyncFetch() noexcept = default;

void
TidalAsyncFetch::Start(Event::Duration timeout) noexcept
{
	assert(items.empty());
	assert(!client.GetEventLoop().IsInside());

	timeout_event.Schedule(timeout);
	StartItems(0);
}

void
TidalAsyncFetch::StartItems(std::size_t _n_finished) noexcept
{
	TidalFetchHandler &handler = *this;

	while (items.size() < specs.size() &&
	       items.size() - _n_finished < MAX_CONCURRENT) {
		const std::size_t i = items.size();
		items.push_back(std::make_unique<TidalFetchItem>(handler, client,
								 TidalRequestSpec{specs[i]},
								 results[i]));
	}
}

void
TidalAsyncFetch::OnTidalFetchItem() noexcept
{
	{
		const std::lock_guard protect{mutex};
		++n_finished;
	}

	item_event.Schedule();
}

void
TidalAsyncFetch::OnItemEvent() noexcept
{
	std::size_t n;

	{
		const std::lock_guard protect{mutex};
		n = n_finished;
	}

	if (n < specs.size()) {
		StartItems(n);
		return;
	}

	timeout_event.Cancel();

	/* this may destroy this object */
	callback();
}

void
TidalAsyncFetch::OnTimeout() noexcept
{
	/* cancel all pending requests; after that, the results will
	   not be modified anymore */
	items.clear();
	item_event.Cancel();

	for (auto &i : results)
		if (!i.finished && !i.error)
			i.error = MakeTimeoutError();

	/* this may destroy this object */
	callback();
}
