// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

#include "TidalApiRequest.hxx"
#include "TidalClient.hxx"

#include <memory>
#include <string>

/**
 * Wait for a session and then send a #TidalApiRequest.  If the access
 * token gets rejected, it will be refreshed and the request will be
 * repeated once.
 */
class TidalRequest final : TidalSessionHandler, TidalApiHandler {
	TidalClient &client;

	const std::string path;

	TidalApiHandler &handler;

	std::unique_ptr<TidalApiRequest> request;

	bool retry = true;

public:
	/**
	 * @param _path the path and query string; the "countryCode"
	 * parameter will be appended
	 *
	 * @param _handler its methods will be called in the event
	 * loop thread and are allowed to destroy this object
	 */
	TidalRequest(TidalClient &_client, std::string &&_path,
		     TidalApiHandler &_handler) noexcept
		:client(_client), path(std::move(_path)), handler(_handler) {}

	/**
	 * Cancels the request.  This may block until a pending
	 * handler call has finished, therefore the caller must not
	 * hold a mutex which is locked by the handler.
	 */
	~TidalRequest() noexcept;

	TidalRequest(const TidalRequest &) = delete;
	TidalRequest &operator=(const TidalRequest &) = delete;

	/**
	 * This method is thread-safe.
	 */
	void Start() noexcept {
		client.AddSessionHandler(*this);
	}

private:
	/* virtual methods from TidalSessionHandler */
	void OnTidalSession() noexcept override;

	/* virtual methods from TidalApiHandler */
	void OnTidalApiSuccess(std::string_view json) override;
	void OnTidalApiError(std::exception_ptr error) noexcept override;
};
