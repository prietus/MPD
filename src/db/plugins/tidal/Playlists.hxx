// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

#include "PlaylistEdit.hxx"
#include "input/plugins/TidalApiRequest.hxx"

#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

struct TidalTrack;
class TidalCatalog;

/**
 * Invoked in the main thread after a playlist was (or may have been)
 * modified.
 */
using TidalPlaylistModified = std::function<void()>;

/*
 * The user's Tidal playlists are available as MPD "stored playlists".
 * Their names begin with "Tidal: ".  Additionally, "Tidal Favorites"
 * contains the user's favorite tracks.
 *
 * All functions must be called in the main thread and may throw
 * #OperationPending.  Those which modify something always do that: the
 * operation sends the modification to Tidal.
 */

/**
 * Does this name refer to a Tidal playlist (which may not exist)?
 */
[[gnu::pure]]
bool
IsTidalPlaylistName(std::string_view name) noexcept;

std::vector<std::string>
ListTidalPlaylists(TidalCatalog &catalog);

std::vector<TidalTrack>
LoadTidalPlaylist(TidalCatalog &catalog, std::string_view name);

void
RenameTidalPlaylist(TidalCatalog &catalog,
		    std::string_view from, std::string_view to,
		    TidalPlaylistModified &&modified);

/**
 * Delete a playlist, but only if it is empty.  Clients often implement
 * "overwrite" by deleting the old playlist first; if saving the new one
 * then failed, the old contents would be lost.
 */
void
DeleteTidalPlaylist(TidalCatalog &catalog, std::string_view name,
		    TidalPlaylistModified &&modified);

/**
 * Collects modifications of one playlist.  Nothing is sent to Tidal
 * before Commit() is called.
 */
class TidalPlaylistSession {
	TidalCatalog &catalog;

	const std::string name;

	/**
	 * The id of the playlist or empty if it does not yet exist.
	 */
	const std::string id;

	const std::string etag;

	/**
	 * The original tracks; only used for #is_favorites.
	 */
	const std::vector<std::string> favorites;

	TidalPlaylistEdit edit;

	const bool is_favorites;

	TidalPlaylistSession(TidalCatalog &_catalog, std::string_view _name,
			     std::string &&_id, std::string &&_etag,
			     std::vector<TidalPlaylistEdit::Item> &&items,
			     bool _is_favorites) noexcept;

public:
	enum class Mode {
		/** the playlist must exist */
		EXISTING,

		/** the playlist must not exist */
		NEW,

		/** create the playlist if it does not exist */
		ANY,
	};

	/**
	 * Throws on error, e.g. if the playlist can not be modified by
	 * the user.
	 */
	static std::unique_ptr<TidalPlaylistSession> Open(TidalCatalog &catalog,
							  std::string_view name,
							  Mode mode);

	const std::string &GetName() const noexcept {
		return name;
	}

	void Append(std::span<const std::string> track_ids);
	void Insert(std::size_t position, std::span<const std::string> track_ids);
	void Remove(std::size_t start, std::size_t end);
	void Move(std::size_t start, std::size_t end, std::size_t to);
	void Clear();

	std::size_t size() const noexcept {
		return edit.size();
	}

	/**
	 * Throws #OperationPending unless there is nothing to do.
	 */
	void Commit(TidalPlaylistModified &&modified);
};

/**
 * The kinds of things which can be favorites of the user.
 */
enum class TidalFavoriteType {
	ALBUM,
	ARTIST,
	MIX,
	TRACK,
};

/**
 * Parse "album", "artist", "mix" or "track".
 */
[[gnu::pure]]
std::optional<TidalFavoriteType>
ParseTidalFavoriteType(std::string_view s) noexcept;

/**
 * The request which adds something to the favorites of the user or
 * removes it.
 *
 * @param user_path the path of the user, e.g. "/users/123"
 * @param id the id of the album, artist, mix or track; it must have
 * been checked with IsTidalId() or IsTidalMixId()
 */
TidalRequestSpec
MakeTidalFavoriteRequest(std::string_view user_path, TidalFavoriteType type,
			 std::string_view id, bool add) noexcept;

/**
 * The ids of all favorites of this type.
 */
std::vector<std::string>
ListTidalFavorites(TidalCatalog &catalog, TidalFavoriteType type);

/**
 * Add something to the favorites of the user or remove it.  Tidal
 * does not mind if this changes nothing.
 */
[[noreturn]]
void
SetTidalFavorite(TidalCatalog &catalog, TidalFavoriteType type,
		 std::string_view id, bool add,
		 TidalPlaylistModified &&modified);
