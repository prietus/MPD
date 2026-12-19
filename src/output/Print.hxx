// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

/*
 * Protocol specific code for the audio output library.
 *
 */

#ifndef MPD_OUTPUT_PRINT_HXX
#define MPD_OUTPUT_PRINT_HXX

struct AudioFormat;
class Response;
class MultipleOutputs;

/**
 * @param decoder_audio_format the format in which the decoder gives
 * the song which is being played (undefined if none is)
 * @param cross_fade does the player mix the end of each song with
 * the beginning of the next one?
 */
void
printAudioDevices(Response &r, const MultipleOutputs &outputs,
		  const AudioFormat &decoder_audio_format,
		  bool cross_fade);

#endif
