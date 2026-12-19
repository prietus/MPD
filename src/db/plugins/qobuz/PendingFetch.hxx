// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

#include "Fetch.hxx"
#include "event/PendingOperation.hxx"

#include <memory>
#include <string>
#include <vector>

class EventLoop;
class QobuzClient;
class QobuzResponseCache;

/**
 * A #PendingOperation which adds responses to a #QobuzResponseCache.
 */
class QobuzPendingFetch final : public PendingOperation {
	/**
	 * This is a std::shared_ptr because the database may be closed
	 * meanwhile.
	 */
	const std::shared_ptr<QobuzResponseCache> cache;

	const std::vector<std::string> paths;

	QobuzAsyncFetch fetch;

	Callback callback;

public:
	QobuzPendingFetch(EventLoop &event_loop, QobuzClient &client,
			  std::shared_ptr<QobuzResponseCache> _cache,
			  std::vector<std::string> &&_paths) noexcept;

	/* virtual methods from PendingOperation */
	void Start(Callback _callback) noexcept override;

private:
	void OnFetchFinished() noexcept;
};
