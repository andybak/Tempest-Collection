// The native VLM: what VLM makes of the music each frame - the analysis at the start of the GPU module psi (run after
// all six sub-effects): the DSP's 64 FFT bins smoothed and peak-held, then five bands (the avbank) -> a decaying
// level each and a trigger with a self-adjusting threshold, into 'trig'. Our code from what psi computes; checked
// against the emulated one (vlm_blitcheck, VLM_BLITCHECK: "audiocheck").
#pragma once

#include <cstdint>

#include "vlm_params.h"   // Bus

namespace vlm_audio {

constexpr uint32_t kFft = 0xF1B034;   // the DSP's FFT magnitudes (longs) psi reads, in DSP RAM
constexpr uint32_t kTrig = 0xF03F3C;  // trig: bits 0-4 the bands that fired this frame, 8-12 flipped by each firing

// One frame's analysis. table = [in_buf] (psi's pointer table: +28 cobuf, +36 avbank, +40 the band levels, +44).
// window[i] = the 4 FFT longs bin i averages (kFft + 4 i .. + 12; the DSP may write new ones while psi reads, so the
// check gives each bin what the GPU read; natively they come from one array).
void Analyse(vlm_params::Bus& m, uint32_t table, const uint32_t window[64][4]);

}  // namespace vlm_audio
