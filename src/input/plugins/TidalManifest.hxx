// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

#include "TidalDash.hxx"

#include <string>
#include <string_view>
#include <variant>

/**
 * Either the URL of a file or a list of segments.
 */
using TidalStream = std::variant<std::string, TidalDashManifest>;

/**
 * Parse a "playbackinfopostpaywall" response.
 *
 * Throws if there is nothing which can be played, e.g. because the
 * stream is encrypted.
 */
TidalStream
ParseTidalPlaybackInfo(std::string_view json);
