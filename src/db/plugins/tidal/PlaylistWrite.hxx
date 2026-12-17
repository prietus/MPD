// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

#include "Playlists.hxx"
#include "event/FineTimerEvent.hxx"
#include "event/PendingOperation.hxx"
#include "input/plugins/TidalFetch.hxx"

#include <memory>
#include <optional>
#include <string>
#include <vector>

class TidalResponseCache;

struct TidalWriteStep {
	TidalRequestSpec spec;

	enum class Type {
		/** just send the request */
		SIMPLE,

		/**
		 * Modify a playlist: replace "{}" in the path with its
		 * id, and send the current "ETag".
		 */
		PLAYLIST,

		/**
		 * Create a playlist which is then used by the following
		 * steps.
		 */
		CREATE,
	} type;
};

/**
 * Sends a sequence of modifications to Tidal, one after another, and
 * stops after the first error.
 */
class TidalPlaylistWrite final : public PendingOperation {
	EventLoop &event_loop;
	TidalClient &client;
	const std::shared_ptr<TidalResponseCache> cache;
	const TidalPlaylistModified modified;

	std::string id;

	/**
	 * The current version of the playlist or empty if unknown.
	 * Initially, this is the version the modifications were made
	 * for; after each modification, it is the new version
	 * reported by the server.  The server rejects the
	 * modification if this is not the current version.
	 */
	std::string current_etag;

	/**
	 * The version which was sent with the last modification.
	 */
	std::string sent_etag;

	const std::vector<TidalWriteStep> steps;
	std::size_t next_step = 0;

	std::optional<TidalAsyncFetch> fetch;

	/**
	 * Delays repeating a modification, see OnEtag().
	 */
	FineTimerEvent retry_timer;

	/**
	 * How often was the current step rejected because of the
	 * version?
	 */
	unsigned n_rejected = 0;

	Callback callback;

	std::exception_ptr error;

	bool running = false;

public:
	TidalPlaylistWrite(EventLoop &_event_loop, TidalClient &_client,
			   std::shared_ptr<TidalResponseCache> _cache,
			   TidalPlaylistModified &&_modified,
			   std::string_view _id, std::string_view _etag,
			   std::vector<TidalWriteStep> &&_steps) noexcept;

	~TidalPlaylistWrite() noexcept override;

	/* virtual methods from PendingOperation */
	void Start(Callback _callback) noexcept override;
	bool Finish() override;

private:
	void Submit(TidalRequestSpec &&spec,
		    BoundMethod<void() noexcept> _callback) noexcept;

	void Next() noexcept;
	void Done() noexcept;

	/**
	 * Discard all cached data which may be obsolete now.
	 */
	void Invalidate() noexcept;

	[[gnu::pure]]
	std::exception_ptr MakeConflictError() const noexcept;

	void OnEtag() noexcept;
	void OnStep() noexcept;
};
