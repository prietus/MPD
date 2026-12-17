// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#include "TidalMp4.hxx"
#include "TidalDash.hxx"

#include <cassert>
#include <stdexcept>

using std::string_view_literals::operator""sv;

static void
Append16(std::string &dest, uint_least16_t value) noexcept
{
	dest.push_back(static_cast<char>(value >> 8));
	dest.push_back(static_cast<char>(value));
}

static void
Append32(std::string &dest, uint_least32_t value) noexcept
{
	Append16(dest, static_cast<uint_least16_t>(value >> 16));
	Append16(dest, static_cast<uint_least16_t>(value));
}

/**
 * Throws if the buffer is too small.
 */
static uint_least32_t
Read32(std::string_view src, std::size_t position)
{
	if (src.size() < 4 || position > src.size() - 4)
		throw std::runtime_error{"Malformed MP4 box"};

	uint_least32_t value = 0;
	for (const char ch : src.substr(position, 4))
		value = (value << 8) | static_cast<unsigned char>(ch);
	return value;
}

/**
 * Find a child box and return its payload.
 *
 * Throws if there is no such box.
 */
static std::string_view
FindBox(std::string_view src, std::string_view type)
{
	while (!src.empty()) {
		const std::size_t size = Read32(src, 0);
		if (size < 8 || size > src.size())
			throw std::runtime_error{"Malformed MP4 box"};

		if (src.substr(4, 4) == type)
			return src.substr(8, size - 8);

		src.remove_prefix(size);
	}

	throw std::runtime_error{"MP4 box not found"};
}

static uint_least32_t
GetTrackId(std::string_view initialization)
{
	const auto tkhd = FindBox(FindBox(FindBox(initialization, "moov"sv),
					  "trak"sv),
				  "tkhd"sv);

	/* the first byte is the version, which determines the size of
	   the two time stamps before the track id */
	const bool large = !tkhd.empty() && tkhd.front() == 1;
	return Read32(tkhd, large ? 20 : 12);
}

std::string
MakeTidalSegmentIndex(std::string_view initialization,
		      const TidalDashManifest &manifest,
		      uint_least32_t slot_size)
{
	/* the most significant bit is the "reference_type" */
	assert(slot_size < 0x80000000U);

	if (manifest.segments.size() > 0xffff)
		throw std::runtime_error{"Too many segments"};

	std::string box;
	const std::size_t size = 32 + manifest.segments.size() * 12;
	box.reserve(size);

	Append32(box, static_cast<uint_least32_t>(size));
	box.append("sidx"sv);
	Append32(box, 0); // version, flags
	Append32(box, GetTrackId(initialization));
	Append32(box, manifest.timescale);
	Append32(box, 0); // earliest_presentation_time
	Append32(box, 0); // first_offset
	Append16(box, 0); // reserved
	Append16(box, static_cast<uint_least16_t>(manifest.segments.size()));

	for (const auto &i : manifest.segments) {
		Append32(box, slot_size);
		Append32(box, i.duration);
		Append32(box, 0x90000000U); // starts_with_SAP, SAP_type=1
	}

	assert(box.size() == size);
	return box;
}

std::string
MakeMp4FreeHeader(uint_least32_t size) noexcept
{
	assert(size >= 8);

	std::string box;
	Append32(box, size);
	box.append("free"sv);
	return box;
}
