// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

#include "TidalRequest.hxx"
#include "input/RemoteTagScanner.hxx"

struct Tag;

/**
 * Throws on error.
 */
Tag
ParseTidalTrack(std::string_view json);

class TidalTagScanner final
	: public RemoteTagScanner, TidalApiHandler
{
	TidalRequest request;

	RemoteTagHandler &handler;

public:
	TidalTagScanner(TidalClient &client,
			std::string_view track_id,
			RemoteTagHandler &_handler) noexcept;

	/* virtual methods from RemoteTagScanner */
	void Start() noexcept override {
		request.Start();
	}

private:
	/* virtual methods from TidalApiHandler */
	void OnTidalApiSuccess(std::string_view json) override;
	void OnTidalApiError(std::exception_ptr error) noexcept override;
};
