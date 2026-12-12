// audio_pace.h - keeps a steady cushion of sound queued for the device (2026-12-06; NOTES.md "T2K sound underruns").
// The game's sound comes per emulated frame, paced by the wall clock; the device eats it on its own clock and in its
// own periods. Without a managed cushion the queue wandered between 0 and ~25 ms (a sawtooth: the frame pacing runs
// ~0.2% slow, then catches up a frame) and the device ran dry every few seconds - short gaps heard as crackle, worse
// on jittery machines (a player on a Mac with CrossOver). Here:
//  - a target cushion (30 ms, at least 1.5 device periods), held by nudging the playback speed by at most 0.5%
//    (SDL_SetAudioStreamFrequencyRatio; inaudible) instead of dropping whole frames;
//  - priming: the device waits until the cushion is filled (at start, and after sound stopped - menu, pause);
//  - an underrun during play raises the cushion by 10 ms (up to 120 ms): a fast PC stays at low latency, a jittery
//    one finds its own level in a few seconds.
// Test switches: SOUND_LOG=1 (once a second: underruns, cushion, queue range, speed), SOUND_TARGET_MS=n (start
// cushion), SOUND_PACE=0 (the old behaviour: no cushion, a frame dropped past 100 ms).
#pragma once

#include <SDL3/SDL.h>

#include <cstddef>
#include <cstdint>

namespace audio_pace {

// Opens the default playback device for interleaved 16-bit stereo at rate (the core's, e.g. 48043.6 Hz). nullptr if
// there is no device.
SDL_AudioStream* Open(double rate);

// Queues one emulated frame's sound (n interleaved samples) through volume::Put.
void Put(const int16_t* d, size_t n);

// Once per present: the SOUND_LOG line.
void Tick();

void Close();

}  // namespace audio_pace
