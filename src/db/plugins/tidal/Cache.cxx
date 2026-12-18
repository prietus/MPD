// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#include "Cache.hxx"
#include "input/plugins/TidalFetch.hxx"

#include <algorithm>

using std::string_view_literals::operator""sv;

/**
 * The user's collection and search results may change any time, but
 * albums do not.
 */
static constexpr std::chrono::minutes SHORT_EXPIRY{10};
static constexpr std::chrono::hours LONG_EXPIRY{24};

/**
 * This must be long enough for a suspended command to finish.
 */
static constexpr std::chrono::seconds ERROR_EXPIRY{30};

static constexpr std::size_t MAX_OWN_VERSIONS = 64;

[[gnu::pure]]
static std::chrono::steady_clock::duration
GetExpiry(std::string_view path, const TidalFetchResult &result) noexcept
{
	if (result.error)
		return ERROR_EXPIRY;

	if (path.starts_with("/users/"sv) ||
	    path.starts_with("/playlists/"sv) ||
	    path.starts_with("/search/"sv) ||
	    path.starts_with("/pages/"sv) ||
	    path.starts_with("/mixes/"sv) ||
	    path.starts_with("/v2/feed/"sv) ||
	    path.starts_with("/v2/home/"sv) ||
	    path.starts_with("/v2/favorites/"sv) ||
	    path.find("/radio?"sv) != path.npos)
		return SHORT_EXPIRY;

	return LONG_EXPIRY;
}

void
TidalResponseCache::Forget(std::string_view prefix) noexcept
{
	for (auto i = map.lower_bound(prefix);
	     i != map.end() && i->first.starts_with(prefix);) {
		size -= i->second.body.size();
		i = map.erase(i);
	}
}

void
TidalResponseCache::AddOwnVersion(std::string_view playlist_id,
				  std::string_view etag) noexcept
{
	if (IsOwnVersion(playlist_id, etag))
		return;

	auto &versions = own_versions[std::string{playlist_id}];
	versions.emplace_back(etag);
	if (versions.size() > MAX_OWN_VERSIONS)
		versions.pop_front();
}

bool
TidalResponseCache::IsOwnVersion(std::string_view playlist_id,
				 std::string_view etag) const noexcept
{
	const auto i = own_versions.find(playlist_id);
	return i != own_versions.end() &&
		std::find(i->second.begin(), i->second.end(),
			  etag) != i->second.end();
}

const TidalResponseCache::Item *
TidalResponseCache::Find(std::string_view path,
			 Clock::time_point now) const noexcept
{
	const auto i = map.find(path);
	return i != map.end() && now < i->second.expires
		? &i->second
		: nullptr;
}

void
TidalResponseCache::Put(const std::string &path, TidalFetchResult &&result,
			Clock::time_point now) noexcept
{
	if (size + result.json.size() > max_size)
		Clear();

	const auto expires = now + GetExpiry(path, result);

	auto &item = map[path];
	size -= item.body.size();
	item.body = std::move(result.json);
	item.etag = std::move(result.etag);
	item.error = std::move(result.error);
	item.expires = expires;
	size += item.body.size();
}
