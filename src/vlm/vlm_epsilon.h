// The native VLM: epsilon, the GPU module that draws a 3D point list - theta's particles or the effect's own object
// (the list at [[[in_buf] + 12] + 4 (fx +$98 >> 16 & 1)]: a count, then 32-byte points: x, y, z (their high words),
// colour word, life word), each scaled, turned by three angles, moved, divided by its depth and plotted (vlm_plot:
// mirrors, figures, dot kinds) with its own colour and its life as brightness. Our code from what the module
// computes; checked against the emulated one by vlm_blitcheck's "framecheck".
#pragma once

#include <cstdint>

#include "vlm_params.h"   // Bus

namespace vlm_epsilon {

// One run on the fxobj at fx (drawing into the screen at fx +0); echoing = [$F03F58] bit 0 (echo runs move the
// scale and brightness on). False = a pixel kind with no routine, or a list that never ends (nothing done).
bool Run(vlm_params::Bus& m, uint32_t fx, bool echoing);

}  // namespace vlm_epsilon
