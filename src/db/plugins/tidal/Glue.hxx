// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

#include <string>
#include <string_view>

class TidalCatalog;

/**
 * Identifies something in Tidal which is shown as a directory.
 */
struct TidalItemId {
	enum class Type {
		ALBUM,
		ARTIST,
		MIX,
		PLAYLIST,
	};

	Type type;

	std::string id;
};

/**
 * Functions for command handlers which need features of Tidal that are
 * not part of the #Database interface.  They refer to the "tidal"
 * database, no matter whether it is mounted inside another one.
 *
 * They must be called in the main thread, and they throw
 * #OperationPending instead of blocking if #ScopeAllowPending allows
 * it.
 */

/**
 * @return nullptr if the "tidal" database is not enabled
 */
[[gnu::pure]]
TidalCatalog *
GetTidalCatalog() noexcept;

/**
 * Is this the name of a stored playlist which is managed by Tidal, and
 * is the "tidal" database enabled?
 */
[[gnu::pure]]
bool
IsTidalPlaylist(std::string_view name) noexcept;

/**
 * Is this the URI of a Tidal track, and is the "tidal" database
 * enabled?
 */
[[gnu::pure]]
bool
IsTidalTrack(std::string_view uri) noexcept;

/**
 * Load the cover (a JPEG image) of a track.
 *
 * Throws on error.
 *
 * @param uri a URI which was accepted by IsTidalTrack()
 * @return the image or an empty string if there is none; it is valid
 * until this function is called again
 */
std::string_view
ReadTidalCover(std::string_view uri);

/**
 * Determine what a directory of the database is in Tidal.
 *
 * Throws #DatabaseError if it is not an album, artist, mix or
 * playlist.
 *
 * @param uri a URI in the database of MPD, i.e. it includes the name
 * of the directory in which the "tidal" database is mounted
 */
TidalItemId
ResolveTidalDirectory(std::string_view uri);
