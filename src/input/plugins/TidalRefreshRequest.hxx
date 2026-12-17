// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

#include "lib/curl/AsyncRequest.hxx"
#include "lib/curl/StringHandler.hxx"

struct TidalSession;

class TidalRefreshHandler {
public:
	virtual void OnTidalRefreshSuccess(std::string_view json) noexcept = 0;
	virtual void OnTidalRefreshError(std::exception_ptr error) noexcept = 0;
};

/**
 * Obtain a new access token using the refresh token.
 */
class TidalRefreshRequest final : Curl::StringResponseHandler {
	Curl::AsyncRequest request;

	TidalRefreshHandler &handler;

public:
	TidalRefreshRequest(CurlGlobal &curl, const char *auth_url,
			    const TidalSession &session,
			    TidalRefreshHandler &_handler);

	/**
	 * Must be called in the event loop thread.
	 */
	void Start() {
		request.Start();
	}

private:
	/* virtual methods from CurlResponseHandler */
	void OnEnd() override;
	void OnError(std::exception_ptr e) noexcept override;
};
