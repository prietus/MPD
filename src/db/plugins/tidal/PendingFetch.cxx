// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#include "PendingFetch.hxx"
#include "Cache.hxx"
#include "Limits.hxx"

static std::vector<TidalRequestSpec>
ToSpecs(const std::vector<std::string> &paths) noexcept
{
	std::vector<TidalRequestSpec> result;
	result.reserve(paths.size());
	for (const auto &i : paths)
		result.emplace_back(std::string{i});
	return result;
}

TidalPendingFetch::TidalPendingFetch(EventLoop &event_loop, TidalClient &client,
				     std::shared_ptr<TidalResponseCache> _cache,
				     std::vector<std::string> &&_paths) noexcept
	:cache(std::move(_cache)),
	 paths(std::move(_paths)),
	 fetch(event_loop, client, ToSpecs(paths),
	       BIND_THIS_METHOD(OnFetchFinished))
{
}

void
TidalPendingFetch::Start(Callback _callback) noexcept
{
	callback = _callback;
	fetch.Start(TIDAL_FETCH_TIMEOUT);
}

void
TidalPendingFetch::OnFetchFinished() noexcept
{
	const auto now = std::chrono::steady_clock::now();
	auto &results = fetch.GetResults();

	for (std::size_t i = 0; i < paths.size(); ++i)
		cache->Put(paths[i], std::move(results[i]), now);

	/* this may destroy this object */
	callback();
}
