// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

#include <string>
#include <string_view>

/**
 * Extract the stream URL from a "playbackinfopostpaywall" response.
 *
 * Throws if there is no URL which can be played, e.g. because the
 * stream is encrypted.
 */
std::string
ParseTidalPlaybackInfo(std::string_view json);
