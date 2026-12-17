// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

#include <span>
#include <string>
#include <string_view>
#include <vector>

struct TidalAlbum;
struct TidalArtist;
struct TidalPlaylist;

/**
 * Convert an arbitrary string to a valid path segment.
 */
std::string
MakeTidalPathSegment(std::string_view name) noexcept;

/**
 * Generate unique directory names for all items.  If several items
 * have the same name, then their id is appended.
 *
 * @return one name for each item
 */
std::vector<std::string>
MakeTidalNames(std::span<const TidalArtist> artists);

std::vector<std::string>
MakeTidalNames(std::span<const TidalPlaylist> playlists);

/**
 * @param with_artist include the artist name?
 */
std::vector<std::string>
MakeTidalNames(std::span<const TidalAlbum> albums, bool with_artist);
