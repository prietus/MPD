// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

#include <span>
#include <string>
#include <string_view>
#include <vector>

struct QobuzAlbum;
struct QobuzArtist;
struct QobuzPlaylist;

/**
 * Convert an arbitrary string to a valid path segment.
 */
std::string
MakeQobuzPathSegment(std::string_view name) noexcept;

/**
 * Generate unique directory names for all items.  If several items
 * have the same name, then their id is appended.
 *
 * @return one name for each item
 */
std::vector<std::string>
MakeQobuzNames(std::span<const QobuzArtist> artists);

std::vector<std::string>
MakeQobuzNames(std::span<const QobuzPlaylist> playlists);

/**
 * @param with_artist include the artist name?
 */
std::vector<std::string>
MakeQobuzNames(std::span<const QobuzAlbum> albums, bool with_artist);
