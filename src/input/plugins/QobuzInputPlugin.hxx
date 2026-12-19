// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#ifndef INPUT_QOBUZ_HXX
#define INPUT_QOBUZ_HXX

class QobuzClient;

extern const struct InputPlugin qobuz_input_plugin;

/**
 * Returns the client of the "qobuz" input plugin or nullptr if the
 * plugin is not configured.  It is used by the "qobuz" database
 * plugin.
 */
[[gnu::pure]]
QobuzClient *
GetQobuzClient() noexcept;

#endif
