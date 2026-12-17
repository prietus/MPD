// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

#include "TidalApiRequest.hxx"
#include "event/CoarseTimerEvent.hxx"
#include "event/InjectEvent.hxx"
#include "thread/Mutex.hxx"
#include "util/BindMethod.hxx"

#include <chrono>
#include <cstddef>
#include <exception>
#include <memory>
#include <span>
#include <string>
#include <vector>

class TidalClient;
class TidalFetchItem;

struct TidalFetchResult {
	/**
	 * The response body (only if there is no #error).  This is
	 * JSON or an image, see #TidalApiRequest.
	 */
	std::string json;

	/**
	 * The "ETag" response header or empty if there is none.
	 */
	std::string etag;

	std::exception_ptr error;

	/**
	 * Was there a successful response?
	 */
	bool finished = false;
};

class TidalFetchHandler {
public:
	/**
	 * One request has finished, and its #TidalFetchResult has been
	 * filled.  This is called in the I/O thread.
	 */
	virtual void OnTidalFetchItem() noexcept = 0;
};

/**
 * Send several requests to the Tidal API (concurrently) and wait for
 * all responses.  This must not be called in the I/O thread.
 *
 * @param paths a list of paths, see #TidalRequest
 * @return one result for each path
 */
std::vector<TidalFetchResult>
TidalFetch(TidalClient &client, std::span<const std::string> paths,
	   std::chrono::steady_clock::duration timeout);

/**
 * Like TidalFetch(), but does not block.  All methods must be called
 * in the thread which runs the given #EventLoop (which must not be
 * the one used by the #TidalClient).
 */
class TidalAsyncFetch final : TidalFetchHandler {
	using Callback = BoundMethod<void() noexcept>;

	TidalClient &client;

	const std::vector<TidalRequestSpec> specs;

	const Callback callback;

	InjectEvent item_event;
	CoarseTimerEvent timeout_event;

	/**
	 * Protects #n_finished.
	 */
	Mutex mutex;

	std::size_t n_finished = 0;

	/**
	 * Never resized, because the items have references to its
	 * elements.
	 */
	std::vector<TidalFetchResult> results;

	/**
	 * Declared last, so pending requests are canceled before
	 * everything else is destructed.
	 */
	std::vector<std::unique_ptr<TidalFetchItem>> items;

public:
	/**
	 * @param _callback invoked after all requests have finished;
	 * it is allowed to destroy this object
	 */
	TidalAsyncFetch(EventLoop &event_loop, TidalClient &_client,
			std::vector<TidalRequestSpec> &&_specs,
			Callback _callback) noexcept;

	/**
	 * Cancels all pending requests.
	 */
	~TidalAsyncFetch() noexcept;

	void Start(Event::Duration timeout) noexcept;

	/**
	 * Returns one result for each request.  May only be called after
	 * the callback has been invoked.
	 */
	std::vector<TidalFetchResult> &GetResults() noexcept {
		return results;
	}

private:
	void StartItems(std::size_t _n_finished) noexcept;

	void OnItemEvent() noexcept;
	void OnTimeout() noexcept;

	/* virtual methods from TidalFetchHandler */
	void OnTidalFetchItem() noexcept override;
};
