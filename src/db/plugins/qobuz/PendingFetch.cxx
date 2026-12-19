// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#include "PendingFetch.hxx"
#include "Cache.hxx"

QobuzPendingFetch::QobuzPendingFetch(EventLoop &event_loop, QobuzClient &client,
				     std::shared_ptr<QobuzResponseCache> _cache,
				     std::vector<std::string> &&_paths) noexcept
	:cache(std::move(_cache)),
	 paths(std::move(_paths)),
	 fetch(event_loop, client, std::vector{paths},
	       BIND_THIS_METHOD(OnFetchFinished))
{
}

void
QobuzPendingFetch::Start(Callback _callback) noexcept
{
	callback = _callback;
	fetch.Start(QOBUZ_FETCH_TIMEOUT);
}

void
QobuzPendingFetch::OnFetchFinished() noexcept
{
	const auto now = std::chrono::steady_clock::now();

	cache->Put(paths, fetch.GetResults(), now);

	/* this may destroy this object */
	callback();
}
