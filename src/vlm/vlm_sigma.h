// The native VLM: sigma, the GPU module that draws the spectrum - one point per music bin (the 64 held bins psi
// keeps), in a row, raised and brightened by its bin, each mirrored up to eight ways or drawn as a small turning
// figure of its own (as alpha's). Our code from what the module computes; checked against the emulated one by
// vlm_blitcheck's "framecheck".
#pragma once

#include <cstdint>

#include "vlm_params.h"   // Bus

namespace vlm_sigma {

// One run on the fxobj at fx (it draws into the screen at fx +0). False = a pixel kind with no routine (fx +$E8 > 3:
// the GPU would jump to 0; nothing done).
bool Run(vlm_params::Bus& m, uint32_t fx);

}  // namespace vlm_sigma
