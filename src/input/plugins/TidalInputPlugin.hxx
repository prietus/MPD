// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

class TidalClient;

extern const struct InputPlugin tidal_input_plugin;

/**
 * Returns the global #TidalClient instance or nullptr if the plugin
 * is not configured.
 */
[[gnu::pure]]
TidalClient *
GetTidalClient() noexcept;
