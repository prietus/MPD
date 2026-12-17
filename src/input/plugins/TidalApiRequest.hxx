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
 * There are three kinds of paths:
 *
 * - "/images/...": a public image; for these, no credentials are sent,
 *   and OnTidalApiSuccess() receives the image data
 *
 * - "/v2/...": version 2 of the API
 *
 * - everything else: version 1 of the API
 */
class TidalApiRequest final : Curl::StringResponseHandler {
	CurlSlist request_headers;

	Curl::AsyncRequest request;

	TidalApiHandler &handler;

	const bool is_image;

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

	[[gnu::pure]]
	static bool IsImagePath(std::string_view path) noexcept {
		return path.starts_with("/images/");
	}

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
