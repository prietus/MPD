// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <vector>

/**
 * A modification of a Tidal playlist which can be done with one
 * request.  All indices refer to the state after all previous
 * modifications.
 */
struct TidalPlaylistChange {
	enum class Type {
		/** remove the items at #indices */
		REMOVE,

		/**
		 * move the (contiguous) items at #indices to #position,
		 * which is always less than the first index
		 */
		MOVE,

		/** insert #track_ids at #position */
		INSERT,
	} type;

	std::vector<std::size_t> indices;
	std::vector<std::string> track_ids;
	std::size_t position = 0;
};

/**
 * Collects modifications of a Tidal playlist and determines how to
 * apply them with as few requests as possible.
 *
 * Some items are not visible to MPD clients (videos and tracks which
 * are not available), but they count for Tidal.  All positions passed
 * to this class refer to visible items only.
 */
class TidalPlaylistEdit {
public:
	struct Item {
		std::string track_id;
		bool visible;
	};

private:
	static constexpr std::size_t NEW = ~std::size_t{};

	struct Entry {
		Item item;

		/**
		 * The original index or #NEW.
		 */
		std::size_t original;
	};

	std::size_t n_original;

	std::vector<Entry> entries;

public:
	explicit TidalPlaylistEdit(std::vector<Item> &&items) noexcept;

	/**
	 * The number of visible items.
	 */
	[[gnu::pure]]
	std::size_t size() const noexcept;

	/**
	 * Are there no items at all (not even invisible ones)?
	 */
	bool empty() const noexcept {
		return entries.empty();
	}

	/* the following methods throw std::out_of_range */

	void Insert(std::size_t position, std::span<const std::string> track_ids);
	void Append(std::span<const std::string> track_ids);
	void Remove(std::size_t start, std::size_t end);

	/**
	 * Like the MPD command "playlistmove": the destination refers
	 * to the list after the items have been removed from it.
	 */
	void Move(std::size_t start, std::size_t end, std::size_t to);

	/**
	 * Remove everything, including invisible items.
	 */
	void Clear() noexcept {
		entries.clear();
	}

	/**
	 * @param max the maximum number of items in one change
	 */
	std::vector<TidalPlaylistChange> GetChanges(std::size_t max) const;

private:
	/**
	 * Convert a position to an index in #entries.
	 */
	std::size_t ToIndex(std::size_t position) const;
};
