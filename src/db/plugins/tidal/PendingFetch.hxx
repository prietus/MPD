// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

#include "event/PendingOperation.hxx"
#include "input/plugins/TidalFetch.hxx"

#include <memory>
#include <string>
#include <vector>

class EventLoop;
class TidalClient;
class TidalResponseCache;

/**
 * A #PendingOperation which adds responses to a #TidalResponseCache.
 */
class TidalPendingFetch final : public PendingOperation {
	/**
	 * This is a std::shared_ptr because the database may be closed
	 * meanwhile.
	 */
	const std::shared_ptr<TidalResponseCache> cache;

	const std::vector<std::string> paths;

	TidalAsyncFetch fetch;

	Callback callback;

public:
	TidalPendingFetch(EventLoop &event_loop, TidalClient &client,
			  std::shared_ptr<TidalResponseCache> _cache,
			  std::vector<std::string> &&_paths) noexcept;

	/* virtual methods from PendingOperation */
	void Start(Callback _callback) noexcept override;

private:
	void OnFetchFinished() noexcept;
};
