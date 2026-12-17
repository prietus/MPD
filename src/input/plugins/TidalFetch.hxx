// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

#include <chrono>
#include <exception>
#include <span>
#include <string>
#include <vector>

class TidalClient;

struct TidalFetchResult {
	/**
	 * The response body (only if there is no #error).
	 */
	std::string json;

	std::exception_ptr error;
};

/**
 * Send several requests to the Tidal API (concurrently) and wait for
 * all responses.  This must not be called in the I/O thread.
 *
 * @param paths a list of paths, see #TidalRequest
 * @return one result for each path
 */
std::vector<TidalFetchResult>
TidalFetch(TidalClient &client, std::span<const std::string> paths,
	   std::chrono::steady_clock::duration timeout);
