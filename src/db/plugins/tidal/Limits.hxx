// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

#include <chrono>

/**
 * The maximum duration of a group of concurrent requests.
 */
static constexpr std::chrono::seconds TIDAL_FETCH_TIMEOUT{20};
