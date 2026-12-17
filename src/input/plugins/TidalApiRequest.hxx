// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

#include "lib/curl/AsyncRequest.hxx"
#include "lib/curl/Slist.hxx"
#include "lib/curl/StringHandler.hxx"

#include <string>

class TidalClient;
struct TidalSession;

class TidalApiHandler {
public:
	/**
	 * @param json the response body; it is owned by the
	 * #TidalApiRequest, and the method may throw (which leads to
	 * an OnTidalApiError() call), but only before it destroys the
	 * request
	 */
	virtual void OnTidalApiSuccess(std::string_view json) = 0;
	virtual void OnTidalApiError(std::exception_ptr error) noexcept = 0;
};

/**
 * An authenticated GET request to the Tidal API.  All methods must be
 * called in the event loop thread.
 *
 * Paths beginning with "/v2/" refer to version 2 of the API, all others
 * to version 1.
 */
class TidalApiRequest final : Curl::StringResponseHandler {
	CurlSlist request_headers;

	Curl::AsyncRequest request;

	TidalApiHandler &handler;

	/**
	 * The access token used by this request.
	 */
	const std::string access_token;

public:
	/**
	 * @param path the path (and query string), see above
	 */
	TidalApiRequest(TidalClient &client, const TidalSession &session,
			std::string_view path,
			TidalApiHandler &_handler);

	const std::string &GetAccessToken() const noexcept {
		return access_token;
	}

	void Start() {
		request.Start();
	}

private:
	/* virtual methods from CurlResponseHandler */
	void OnEnd() override;
	void OnError(std::exception_ptr e) noexcept override;
};
