// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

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

class QobuzClient;
class QobuzFetchItem;

/**
 * The maximum duration of a group of concurrent requests.
 */
static constexpr std::chrono::seconds QOBUZ_FETCH_TIMEOUT{30};

struct QobuzFetchResult {
	/**
	 * The response body (only if there is no #error): JSON or an
	 * image.
	 */
	std::string body;

	std::exception_ptr error;

	/**
	 * Was there a successful response?
	 */
	bool finished = false;
};

class QobuzFetchHandler {
public:
	/**
	 * One request has finished, and its #QobuzFetchResult has been
	 * filled.  This is called in the I/O thread.
	 */
	virtual void OnQobuzFetchItem() noexcept = 0;
};

/**
 * Is this the address of one of Qobuz's public images?  Only these
 * are allowed as "path" instead of an API method.
 */
[[gnu::pure]]
bool
IsQobuzImageUrl(std::string_view url) noexcept;

/**
 * Send several requests to Qobuz (concurrently) and wait for all
 * responses.  This must not be called in the I/O thread.
 *
 * Throws if the user is not logged in.
 *
 * @param paths each one is either an API method with its parameters
 * (e.g. "album/get?album_id=1"; it is sent with the user's
 * credentials) or the address of an image (see IsQobuzImageUrl())
 * @return one result for each path
 */
std::vector<QobuzFetchResult>
QobuzFetch(QobuzClient &client, std::span<const std::string> paths,
	   std::chrono::steady_clock::duration timeout);

/**
 * Like QobuzFetch(), but does not block.  All methods must be called
 * in the thread which runs the given #EventLoop (which must not be
 * the one used by the #QobuzClient).
 */
class QobuzAsyncFetch final : QobuzFetchHandler {
	using Callback = BoundMethod<void() noexcept>;

	QobuzClient &client;

	const std::vector<std::string> paths;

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
	std::vector<QobuzFetchResult> results;

	std::vector<std::unique_ptr<QobuzFetchItem>> items;

public:
	/**
	 * @param _callback invoked after all requests have finished;
	 * it is allowed to destroy this object
	 */
	QobuzAsyncFetch(EventLoop &event_loop, QobuzClient &_client,
			std::vector<std::string> &&_paths,
			Callback _callback) noexcept;

	/**
	 * Cancels all pending requests.
	 */
	~QobuzAsyncFetch() noexcept;

	void Start(Event::Duration timeout) noexcept;

	/**
	 * Returns one result for each request.  May only be called after
	 * the callback has been invoked.
	 */
	std::vector<QobuzFetchResult> &GetResults() noexcept {
		return results;
	}

private:
	void StartItems(std::size_t _n_finished) noexcept;

	void OnItemEvent() noexcept;
	void OnTimeout() noexcept;

	/* virtual methods from QobuzFetchHandler */
	void OnQobuzFetchItem() noexcept override;
};
