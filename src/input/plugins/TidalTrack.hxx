// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

#include <nlohmann/json_fwd.hpp>

#include <string_view>

struct Tag;

/**
 * Convert a track object from the Tidal API to a #Tag.
 *
 * Throws on error.
 *
 * @param album_artist the artist of the album or empty if unknown
 * @param date the release date of the album or empty if unknown
 */
Tag
ParseTidalTrack(const nlohmann::json &j,
		std::string_view album_artist={}, std::string_view date={});

/**
 * Like the other overload, but parse a JSON string.
 */
Tag
ParseTidalTrack(std::string_view json);
