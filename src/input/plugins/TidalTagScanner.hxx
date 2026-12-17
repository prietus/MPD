// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

#include "TidalRequest.hxx"
#include "event/InjectEvent.hxx"
#include "input/RemoteTagScanner.hxx"
#include "tag/Tag.hxx"

#include <optional>

class TidalTagScanner final
	: public RemoteTagScanner, TidalApiHandler
{
	TidalRequest request;

	/**
	 * Delivers the #cached_tag.
	 */
	InjectEvent defer_cached;

	std::optional<Tag> cached_tag;

	RemoteTagHandler &handler;

public:
	TidalTagScanner(TidalClient &client,
			std::string_view track_id,
			RemoteTagHandler &_handler) noexcept;

	/* virtual methods from RemoteTagScanner */
	void Start() noexcept override {
		if (cached_tag)
			defer_cached.Schedule();
		else
			request.Start();
	}

private:
	/* InjectEvent callback */
	void OnDeferredCached() noexcept;

	/* virtual methods from TidalApiHandler */
	void OnTidalApiSuccess(std::string_view json) override;
	void OnTidalApiError(std::exception_ptr error) noexcept override;
};
