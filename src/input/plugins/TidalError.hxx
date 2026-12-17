// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

#include <stdexcept>

namespace Curl { struct StringResponse; }

/**
 * An error response from the Tidal API.
 */
class TidalError : public std::runtime_error {
	/**
	 * The HTTP status code.
	 */
	unsigned status;

	/**
	 * The Tidal-specific "subStatus".  0 if unknown.
	 */
	unsigned sub_status;

public:
	TidalError(unsigned _status, unsigned _sub_status,
		   const std::string &msg) noexcept
		:std::runtime_error(msg),
		 status(_status), sub_status(_sub_status) {}

	unsigned GetStatus() const noexcept {
		return status;
	}

	/**
	 * Was the access token rejected, i.e. may the request succeed
	 * after refreshing it?
	 */
	bool IsInvalidToken() const noexcept {
		return status == 401 &&
			(sub_status == 11002 || sub_status == 11003);
	}
};

/**
 * Throw an exception if the response is not a successful JSON
 * response.
 */
void
CheckTidalResponse(const Curl::StringResponse &response);

/**
 * Throw an exception if the response to a modification is not
 * successful.  The response may be empty.
 */
void
CheckTidalWriteResponse(const Curl::StringResponse &response);

/**
 * Throw an exception if the response is not a successful JPEG or PNG
 * image.
 */
void
CheckTidalImageResponse(const Curl::StringResponse &response);
