// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

#include <nlohmann/json_fwd.hpp>

#include <string>
#include <string_view>

struct Tag;

/**
 * Helpers for reading the objects of the Qobuz API, whose members
 * differ from one request to another.
 */
namespace QobuzJson {

/**
 * @return the value or an empty string if there is no such string
 */
[[gnu::pure]]
std::string_view
GetString(const nlohmann::json &j, std::string_view name) noexcept;

/**
 * @return nullptr if there is no such object
 */
[[gnu::pure]]
const nlohmann::json *
GetObject(const nlohmann::json &j, std::string_view name) noexcept;

/**
 * @return the value or 0 if there is no such number
 */
[[gnu::pure]]
unsigned
GetUnsigned(const nlohmann::json &j, std::string_view name) noexcept;

/**
 * Ids are numbers in some objects and strings in other ones.
 *
 * @return the id or an empty string if there is none
 */
std::string
GetId(const nlohmann::json &j);

/**
 * The name of an artist is a string in some objects and an object in
 * other ones.
 */
[[gnu::pure]]
std::string_view
GetName(const nlohmann::json &j) noexcept;

/**
 * May this album or track be played?
 */
[[gnu::pure]]
bool
IsStreamable(const nlohmann::json &j) noexcept;

/**
 * Is there a version of this album or track with more than CD
 * quality?
 */
[[gnu::pure]]
bool
IsHires(const nlohmann::json &j) noexcept;

/**
 * The title of an album or a track, with its version
 * (e.g. "Remastered") if there is one.
 */
std::string
GetTitle(const nlohmann::json &j);

/**
 * Returns the release date (YYYY-MM-DD) of an album or a track, or an
 * empty string.
 */
[[gnu::pure]]
std::string_view
GetDate(const nlohmann::json &j) noexcept;

/**
 * Build the tag of a track.
 *
 * @param album the album which contains this track; if nullptr, then
 * the track has an "album" object
 */
Tag
MakeTrackTag(const nlohmann::json &track,
	     const nlohmann::json *album=nullptr);

} // namespace QobuzJson
