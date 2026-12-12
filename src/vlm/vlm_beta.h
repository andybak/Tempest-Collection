// The native VLM: the feedback module (VLM's GPU module "beta") - what it sends to the blitter, worked out from the
// module's inputs (the sub-effect's fxobj and two screen pointers). Our code from what the module computes; checked
// blit by blit against the emulated one (vlm_blitcheck, VLM_BLITCHECK).
#pragma once

#include <cstdint>
#include <functional>
#include <vector>

namespace vlm_beta {

// One blit as beta sets it up: the blitter registers it writes (offsets from $F02200, as in the blitter's map).
struct Blit {
  uint32_t cmd = 0, count = 0;
  uint32_t a1_base = 0, a1_flags = 0, a1_clip = 0, a1_pixel = 0, a1_step = 0, a1_fstep = 0, a1_fpixel = 0,
           a1_inc = 0, a1_finc = 0;
  uint32_t a2_base = 0, a2_flags = 0, a2_pixel = 0, a2_step = 0;
  uint32_t patd = 0, iinc = 0;
  bool fill = false;   // a solid fill (A1 only, pattern data): only cmd, count, a1_base / flags / pixel / step, patd
};

struct Inputs {
  uint32_t fx[64] = {};       // the fxobj's first 256 bytes as longs (fx[i] = offset 4 i)
  uint32_t screen_f44 = 0;    // GPU RAM $F03F44: the screen read from (the last frame)
  uint32_t screen_f54 = 0;    // GPU RAM $F03F54: the screen cleared when the picture is off screen
  std::function<uint8_t(uint32_t)> read_byte;   // main RAM (the sine table at fx[$A4 / 4])
};

// The blits of one run of beta, in order.
std::vector<Blit> Run(const Inputs& in);

}  // namespace vlm_beta
