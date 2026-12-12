// The native VLM: delta, the GPU module that draws flat shapes - a 1-bit picture from the bitmap list (mode 0), or a
// rectangle (modes 2, 4) - coloured by a colour field that steps across and down the shape; mode 3 draws nothing and
// hands a position and colour to the 68K. Our code from what the module computes; checked against the emulated one
// by vlm_blitcheck's "framecheck".
#pragma once

#include <cstdint>

#include "vlm_params.h"   // Bus

namespace vlm_delta {

// One run on the fxobj at fx, drawing into screen ([$F03F40]); mode = [$F03F5C]. False = mode 1 (never used, not
// modelled; nothing done).
bool Run(vlm_params::Bus& m, uint32_t fx, uint32_t screen, uint32_t mode);

}  // namespace vlm_delta
