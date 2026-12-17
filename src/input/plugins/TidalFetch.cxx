// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#include "TidalFetch.hxx"
#include "TidalClient.hxx"
#include "TidalRequest.hxx"
#include "event/Loop.hxx"
#include "thread/Cond.hxx"
#include "thread/Mutex.hxx"

#include <cassert>
#include <memory>
#include <stdexcept>

/**
 * The maximum number of concurrent requests.
 */
static constexpr std::size_t MAX_CONCURRENT = 16;

namespace {

struct FetchContext {
	Mutex mutex;
	Cond cond;

	/**
	 * The number of requests which have been started, but have
	 * not yet finished.
	 */
	std::size_t n_pending = 0;
};

class FetchItem final : TidalApiHandler {
	FetchContext &context;
	TidalFetchResult &result;

	TidalRequest request;

public:
	FetchItem(FetchContext &_context, TidalClient &client,
		  const std::string &path, TidalFetchResult &_result) noexcept
		:context(_context), result(_result),
		 request(client, std::string{path}, *this)
	{
		request.Start();
	}

private:
	/* virtual methods from TidalApiHandler */
	void OnTidalApiSuccess(std::string_view json) override {
		const std::lock_guard protect{context.mutex};
		result.json = json;
		Finish();
	}

	void OnTidalApiError(std::exception_ptr error) noexcept override {
		const std::lock_guard protect{context.mutex};
		result.error = std::move(error);
		Finish();
	}

	void Finish() noexcept {
		assert(context.n_pending > 0);
		--context.n_pending;
		context.cond.notify_one();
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

	FetchContext context;

	/* declared last, so pending requests are canceled before
	   everything else is destructed */
	std::vector<std::unique_ptr<FetchItem>> items;
	items.reserve(paths.size());

	std::unique_lock lock{context.mutex};

	while (items.size() < paths.size() || context.n_pending > 0) {
		if (items.size() < paths.size() &&
		    context.n_pending < MAX_CONCURRENT) {
			++context.n_pending;

			const std::size_t i = items.size();
			lock.unlock();
			items.push_back(std::make_unique<FetchItem>(context, client,
								    paths[i],
								    results[i]));
			lock.lock();
			continue;
		}

		const auto now = std::chrono::steady_clock::now();
		if (now >= deadline) {
			/* the lock must be released before canceling
			   the requests */
			lock.unlock();
			throw std::runtime_error{"Timeout while waiting for Tidal"};
		}

		context.cond.wait_for(lock, deadline - now);
	}

	lock.unlock();
	return results;
}
