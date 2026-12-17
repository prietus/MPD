// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

/**
 * A list of segments obtained from a DASH manifest.  Concatenating
 * the initialization segment and all media segments results in a
 * fragmented MP4 file.
 */
struct TidalDashManifest {
	std::string initialization_url;

	struct Segment {
		std::string url;

		/**
		 * The duration of this segment in #timescale units.
		 */
		uint_least32_t duration;
	};

	std::vector<Segment> segments;

	/**
	 * The number of time units per second.
	 */
	uint_least32_t timescale = 1;
};

/**
 * Parse a DASH manifest.  Only the subset used by Tidal is supported:
 * one period with a "SegmentTemplate" and a "SegmentTimeline".
 *
 * Throws on error, e.g. if the stream is encrypted.
 */
TidalDashManifest
ParseTidalDashManifest(std::string_view xml);
