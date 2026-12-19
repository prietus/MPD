// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

#include <string_view>

/**
 * Functions for command handlers which need features of Qobuz that are
 * not part of the #Database interface.  They refer to the "qobuz"
 * database, no matter whether it is mounted inside another one.
 *
 * They must be called in the main thread, and they throw
 * #OperationPending instead of blocking if #ScopeAllowPending allows
 * it.
 */

/**
 * Is this the URI of a Qobuz track, and is the "qobuz" database
 * enabled?
 */
[[gnu::pure]]
bool
IsQobuzTrack(std::string_view uri) noexcept;

/**
 * Returns the cover (a JPEG image) of the album of the given track or
 * an empty string if there is none.  The returned string is valid
 * until the next call of any function of the "qobuz" database.
 *
 * @param uri a URI accepted by IsQobuzTrack()
 */
std::string_view
ReadQobuzCover(std::string_view uri);
