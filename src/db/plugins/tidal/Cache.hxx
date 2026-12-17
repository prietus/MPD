// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

#include <chrono>
#include <cstddef>
#include <deque>
#include <exception>
#include <map>
#include <string>
#include <string_view>

struct TidalFetchResult;

/**
 * Caches responses from the Tidal API.
 *
 * This class is not thread-safe.
 */
class TidalResponseCache {
	using Clock = std::chrono::steady_clock;

public:
	struct Item {
		/**
		 * The response body: JSON or an image.
		 */
		std::string body;

		/**
		 * The "ETag" response header or empty if there is
		 * none.
		 */
		std::string etag;

		/**
		 * If this is set, then the request has failed.
		 * Errors are remembered for a short time, because a
		 * command which was suspended to wait for this
		 * response needs to see it when it is repeated.
		 */
		std::exception_ptr error;

		Clock::time_point expires;
	};

private:
	const std::size_t max_size;

	std::map<std::string, Item, std::less<>> map;

	/**
	 * The total size of all response bodies.
	 */
	std::size_t size = 0;

	/**
	 * The most recent versions ("ETag") of each playlist which
	 * were created or replaced by us.  The key is the playlist
	 * id.
	 */
	std::map<std::string, std::deque<std::string>, std::less<>> own_versions;

public:
	explicit TidalResponseCache(std::size_t _max_size) noexcept
		:max_size(_max_size) {}

	void Clear() noexcept {
		map.clear();
		size = 0;
	}

	/**
	 * Remove all items whose path begins with this prefix.
	 */
	void Forget(std::string_view prefix) noexcept;

	/**
	 * Remember that this version of a playlist was created or
	 * replaced by us.
	 */
	void AddOwnVersion(std::string_view playlist_id,
			   std::string_view etag) noexcept;

	[[gnu::pure]]
	bool IsOwnVersion(std::string_view playlist_id,
			  std::string_view etag) const noexcept;

	/**
	 * @return nullptr if there is no such item or if it has
	 * expired
	 */
	[[gnu::pure]]
	const Item *Find(std::string_view path,
			 Clock::time_point now) const noexcept;

	/**
	 * Add or replace an item.  This may invalidate all pointers
	 * returned by Find().
	 */
	void Put(const std::string &path, TidalFetchResult &&result,
		 Clock::time_point now) noexcept;
};
