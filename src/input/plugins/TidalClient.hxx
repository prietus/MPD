// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

#include "TidalRefreshRequest.hxx"
#include "TidalSession.hxx"
#include "TidalTagCache.hxx"
#include "lib/curl/Init.hxx"
#include "thread/Mutex.hxx"
#include "event/InjectEvent.hxx"
#include "fs/AllocatedPath.hxx"
#include "util/IntrusiveList.hxx"

#include <chrono>
#include <exception>
#include <memory>
#include <string>

class TidalSessionHandler
	: public SafeLinkIntrusiveListHook
{
public:
	/**
	 * A session is available (or has failed); call
	 * TidalClient::GetSession() to obtain it.
	 *
	 * This method is called in the event loop thread and is
	 * allowed to destroy this object.
	 */
	virtual void OnTidalSession() noexcept = 0;
};

/**
 * Manages the Tidal session and refreshes the access token on demand.
 *
 * Everything but the handler list is only accessed in the event loop
 * thread.
 */
class TidalClient final : TidalRefreshHandler {
	const std::string base_url, auth_url, image_url;
	const std::string audio_quality;

	const AllocatedPath session_path;

	CurlInit curl;

	InjectEvent defer_handlers;

	TidalSession session;

	/**
	 * The error which occurred during the last refresh.
	 */
	std::exception_ptr error;

	/**
	 * Do not attempt to refresh again until this time point (only
	 * if #error is set).
	 */
	std::chrono::steady_clock::time_point retry_after;

	std::unique_ptr<TidalRefreshRequest> refresh_request;

	/**
	 * Protects #handlers.
	 */
	Mutex mutex;

	IntrusiveList<TidalSessionHandler> handlers;

	TidalTagCache tag_cache;

public:
	TidalClient(EventLoop &event_loop,
		    std::string_view _base_url, std::string_view _auth_url,
		    std::string_view _image_url,
		    std::string_view _audio_quality,
		    AllocatedPath &&_session_path, TidalSession &&_session);

	~TidalClient() noexcept;

	EventLoop &GetEventLoop() const noexcept {
		return defer_handlers.GetEventLoop();
	}

	CurlGlobal &GetCurl() noexcept {
		return *curl;
	}

	TidalTagCache &GetTagCache() noexcept {
		return tag_cache;
	}

	const std::string &GetBaseUrl() const noexcept {
		return base_url;
	}

	const std::string &GetImageUrl() const noexcept {
		return image_url;
	}

	const std::string &GetAudioQuality() const noexcept {
		return audio_quality;
	}

	/**
	 * Request a session.  This method is thread-safe.
	 */
	void AddSessionHandler(TidalSessionHandler &h) noexcept;

	/**
	 * Cancel AddSessionHandler().  Must be called in the event
	 * loop thread.
	 */
	void RemoveSessionHandler(TidalSessionHandler &h) noexcept;

	/**
	 * Throws if no session is available.  Must be called in the
	 * event loop thread.
	 */
	const TidalSession &GetSession() const;

	/**
	 * The server has rejected this access token.  If it is still
	 * the current one, the next AddSessionHandler() call will
	 * refresh it.  Must be called in the event loop thread.
	 */
	void InvalidateAccessToken(std::string_view access_token) noexcept;

private:
	void StartRefresh();
	void SetError(std::exception_ptr _error) noexcept;
	void InvokeHandlers() noexcept;

	/* InjectEvent callback */
	void OnDeferredHandlers() noexcept;

	/* virtual methods from TidalRefreshHandler */
	void OnTidalRefreshSuccess(std::string_view json) noexcept override;
	void OnTidalRefreshError(std::exception_ptr error) noexcept override;
};
