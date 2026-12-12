// The native VLM: one frame of VLM's GPU main loop (omega) - for each of the effect's six sub-effects the echo delay
// lines (dbeast), the echo runs, the live run of its module and the parameter update, then the music analysis (psi).
// Our code from what omega computes; checked whole frames against the emulated one (vlm_blitcheck: "framecheck").
#pragma once

#include <cstdint>
#include <string>

#include "vlm_params.h"   // Bus

namespace vlm_frame {

// GPU RAM the frame reads (the Bus sees it at these addresses too).
constexpr uint32_t kTrig = 0xF03F3C, kDscreen = 0xF03F40, kCscreen = 0xF03F44, kDrawScreen = 0xF03F54,
                   kEchoing = 0xF03F58, kMode = 0xF03F5C, kInBuf = 0xF03F60;

// One frame through the bus. fft = the DSP's 64 x 4 FFT longs psi reads. False (why says what) if a sub-effect runs
// a module not modelled yet; the bus then holds a part frame.
bool Frame(vlm_params::Bus& m, const uint32_t fft[64][4], std::string* why);

}  // namespace vlm_frame
