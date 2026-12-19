// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

#include "AudioFormat.hxx"

/**
 * The number of bits of an integer sample of this format, or 0 if
 * its samples are not integers.
 */
constexpr unsigned
IntegerSampleBits(SampleFormat format) noexcept
{
	switch (format) {
	case SampleFormat::S8:
		return 8;

	case SampleFormat::S16:
		return 16;

	case SampleFormat::S24_P32:
		return 24;

	case SampleFormat::S32:
		return 32;

	case SampleFormat::UNDEFINED:
	case SampleFormat::FLOAT:
	case SampleFormat::DSD:
		break;
	}

	return 0;
}

/**
 * Does a sample keep all of its bits when it is converted from one
 * format to another?  That is so if the format stays the same, and
 * if an integer goes into a wider integer.
 */
constexpr bool
IsLosslessSampleConversion(SampleFormat from, SampleFormat to) noexcept
{
	if (from == SampleFormat::UNDEFINED)
		return false;

	if (from == to)
		return true;

	const unsigned from_bits = IntegerSampleBits(from);
	return from_bits > 0 && IntegerSampleBits(to) >= from_bits;
}

/**
 * Does audio keep all of its bits when it is converted from one
 * format to another?  The sample rate and the number of channels
 * must be the same.
 */
constexpr bool
IsLosslessConversion(const AudioFormat &from, const AudioFormat &to) noexcept
{
	return from.IsFullyDefined() &&
		from.sample_rate == to.sample_rate &&
		from.channels == to.channels &&
		IsLosslessSampleConversion(from.format, to.format);
}
