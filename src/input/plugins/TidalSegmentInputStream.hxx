// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

#include "TidalDash.hxx"
#include "input/InputStream.hxx"
#include "event/CoarseTimerEvent.hxx"
#include "event/InjectEvent.hxx"
#include "thread/Cond.hxx"

#include <exception>
#include <map>
#include <memory>
#include <span>
#include <string>

class CurlGlobal;

/**
 * Present the segments of a #TidalDashManifest as one seekable
 * (fragmented) MP4 file.
 *
 * The sizes of the segments are not known in advance, but seeking
 * requires knowing their positions.  Therefore, each segment is
 * placed in a virtual "slot" with a fixed size, and the rest of the
 * slot is declared as padding (a MP4 "free" box).  A generated "sidx"
 * box tells the demuxer where the slots are, and thus it never needs
 * to read the padding.
 *
 * The layout is: initialization segment, "sidx", slot 1, slot 2, ...
 */
class TidalSegmentInputStream final : public InputStream {
	class Segment;

	CurlGlobal &curl;

	const TidalDashManifest manifest;

	/**
	 * Calls LoadSegments() in the event loop thread.
	 */
	InjectEvent update_event;

	CoarseTimerEvent retry_timer;

	/**
	 * Signalled when there may be new data for Read().
	 */
	Cond cond;

	/**
	 * The initialization segment and the "sidx" box.  Empty until
	 * the stream is "ready".
	 */
	std::string header;

	/**
	 * The segments which are currently in memory (or being
	 * loaded).  Number 0 is the initialization segment, and the
	 * first media segment has number 1.
	 *
	 * Protected by the #mutex, and only modified in the event
	 * loop thread.
	 */
	std::map<std::size_t, std::unique_ptr<Segment>> segments;

	/**
	 * The number of the media segment at the current #offset.
	 */
	std::size_t current = 1;

	/**
	 * A fatal error.
	 */
	std::exception_ptr error;

public:
	TidalSegmentInputStream(std::string_view _uri, Mutex &_mutex,
				CurlGlobal &_curl,
				TidalDashManifest &&_manifest) noexcept;
	~TidalSegmentInputStream() noexcept override;

	/* virtual methods from InputStream */
	void Check() override;
	void Seek(std::unique_lock<Mutex> &lock,
		  offset_type new_offset) override;
	bool IsEOF() const noexcept override;
	bool IsAvailable() const noexcept override;
	std::size_t Read(std::unique_lock<Mutex> &lock,
			 std::span<std::byte> dest) override;

private:
	struct Position {
		std::size_t number;
		std::size_t offset;
	};

	/**
	 * Convert the current #offset (which must be after the
	 * #header and not at the end of the file) to a segment
	 * position.
	 */
	[[gnu::pure]]
	Position GetPosition() const noexcept;

	/**
	 * Modify the #offset and schedule loading the segments which
	 * are needed there.  Caller must lock the mutex.
	 */
	void SetOffset(offset_type new_offset) noexcept;

	/**
	 * Copy data at the current #offset, but do not wait for it.
	 * Caller must lock the mutex.
	 *
	 * Throws on error.
	 *
	 * @return the number of bytes or 0 if there is no data (yet)
	 */
	std::size_t TryRead(std::span<std::byte> dest) const;

	/**
	 * Wake up the client thread.  Caller must lock the mutex.
	 */
	void Notify() noexcept;

	void SetError(std::exception_ptr _error) noexcept;

	/**
	 * Generate the #header.  Caller must lock the mutex.
	 */
	void OnInitialization(std::string_view data);

	/**
	 * Create a new #Segment, but do not start loading it.
	 * Caller must lock the mutex.
	 *
	 * @return nullptr on error (after calling SetError())
	 */
	Segment *AddSegment(std::size_t number, unsigned attempt) noexcept;

	/**
	 * Start loading segments created by AddSegment().  Caller
	 * must not lock the mutex.
	 */
	void StartSegments(std::span<Segment *const> list) noexcept;

	/**
	 * Discard segments which are not needed anymore and load
	 * those which will be needed soon.
	 */
	void LoadSegments() noexcept;

	void OnRetryTimer() noexcept;
};
