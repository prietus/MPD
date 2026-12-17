// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

#include <cstdint>
#include <string>
#include <string_view>

struct TidalDashManifest;

/**
 * Generate a MP4 "Segment Index" box ("sidx") which describes a file
 * where each segment occupies exactly #slot_size bytes.  It allows
 * the MP4 demuxer to seek without having to look at all segments.
 *
 * Throws on error.
 *
 * @param initialization the initialization segment (which contains
 * the "moov" box)
 */
std::string
MakeTidalSegmentIndex(std::string_view initialization,
		      const TidalDashManifest &manifest,
		      uint_least32_t slot_size);

/**
 * Generate the header of a MP4 "free" box, which is padding to be
 * skipped by the MP4 demuxer.
 *
 * @param size the total size of the box including the header
 */
std::string
MakeMp4FreeHeader(uint_least32_t size) noexcept;
