// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

#include "tag/Tag.hxx"
#include "thread/Mutex.hxx"

#include <map>
#include <optional>
#include <string>
#include <string_view>

/**
 * Remembers the tags of tracks which were seen in the database, to
 * avoid having to ask the server for each one when they are added to
 * the queue.
 *
 * This class is thread-safe.
 */
class TidalTagCache {
	static constexpr std::size_t MAX_SIZE = 65536;

	mutable Mutex mutex;

	std::map<std::string, Tag, std::less<>> map;

	/**
	 * Maps track ids to the ids of their cover images.
	 */
	std::map<std::string, std::string, std::less<>> covers;

public:
	void Put(std::string_view track_id, const Tag &tag) noexcept {
		const std::lock_guard protect{mutex};

		if (map.size() >= MAX_SIZE)
			map.clear();

		const auto [i, inserted] = map.try_emplace(std::string{track_id}, tag);
		if (!inserted &&
		    /* don't replace it with a less detailed one:
		       only lists of album tracks have this tag */
		    (tag.HasType(TAG_ALBUM_ARTIST) ||
		     !i->second.HasType(TAG_ALBUM_ARTIST)))
			i->second = Tag{tag};
	}

	void PutCover(std::string_view track_id,
		      std::string_view cover_id) noexcept {
		const std::lock_guard protect{mutex};

		if (covers.size() >= MAX_SIZE)
			covers.clear();

		covers.insert_or_assign(std::string{track_id}, cover_id);
	}

	/**
	 * @return std::nullopt if the track is unknown or an empty
	 * string if it has no cover
	 */
	std::optional<std::string> GetCover(std::string_view track_id) const noexcept {
		const std::lock_guard protect{mutex};

		const auto i = covers.find(track_id);
		if (i == covers.end())
			return std::nullopt;

		return i->second;
	}

	std::optional<Tag> Get(std::string_view track_id) const noexcept {
		const std::lock_guard protect{mutex};

		const auto i = map.find(track_id);
		if (i == map.end())
			return std::nullopt;

		return Tag{i->second};
	}
};
