// The native VLM: alpha, the GPU module that plots dots - figures of points from the wave table, each mirrored up to
// eight ways, each point a pixel, a 2 x 2 dot, a filled square or a small rotating figure of its own. Our code from
// what the module computes; checked against the emulated one (vlm_blitcheck, VLM_BLITCHECK: "alphacheck").
#pragma once

#include <cstdint>

#include "vlm_params.h"   // Bus

namespace vlm_alpha {

// What alpha takes besides its fxobj (GPU RAM, set by omega / the 68K).
struct Globals {
  uint32_t screen = 0;   // where it draws ([$F03F40])
  uint32_t mode = 0;     // [$F03F5C]: 0 starfield, 2 sheet, 9 wave figure (1: never used, not modelled)
  bool update = false;   // [$F03F58] bit 0: echo runs move the figure's own values on (fx +$D4 / +$E0 / +$E4 / +$EC)
};

// One run on the fxobj at fx: draws into the screen and updates the fxobj through the bus. False = a mode or pixel
// kind not modelled yet (nothing done).
bool Run(vlm_params::Bus& m, uint32_t fx, const Globals& g);

}  // namespace vlm_alpha
