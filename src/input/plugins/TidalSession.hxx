// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

#include <chrono>
#include <string>
#include <string_view>

class Path;

/**
 * An OAuth session.  It is stored in a JSON file, because Tidal may
 * replace the refresh token each time it is used.
 */
struct TidalSession {
	/**
	 * The OAuth client which created this session.  The refresh
	 * token can only be used by this client.
	 */
	std::string client_id, client_secret;

	std::string access_token, refresh_token;

	std::string country_code = "US";

	/**
	 * When does the #access_token expire?
	 */
	std::chrono::system_clock::time_point expires{};

	/**
	 * Is the #access_token (presumably) usable?
	 */
	[[gnu::pure]]
	bool IsFresh(std::chrono::system_clock::time_point now) const noexcept {
		return !access_token.empty() &&
			now + std::chrono::minutes{1} < expires;
	}

	/**
	 * Apply the response to a "refresh_token" request.
	 *
	 * Throws on error.
	 */
	void ApplyRefreshResponse(std::string_view json,
				  std::chrono::system_clock::time_point now);
};

/**
 * Throws on error.
 */
TidalSession
ParseTidalSession(std::string_view json);

std::string
SerializeTidalSession(const TidalSession &session);

/**
 * Throws on error.
 */
TidalSession
LoadTidalSession(Path path);

/**
 * Replace the file atomically.  It will only be accessible by the
 * current user.
 *
 * Throws on error.
 */
void
SaveTidalSession(Path path, const TidalSession &session);
