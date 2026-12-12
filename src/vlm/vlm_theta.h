// The native VLM: theta, the GPU module that moves particles - a list of up to 500 (at [[[in_buf] + 12]]: a count,
// then 512 slots of 32 bytes: x, y, z, colour word, life word, vx, vy, vz), a new one spawned every fx +$80 >> 16
// frames at the effect's position with its velocity, colour and life; each frame every live one moves, speeds up by
// the acceleration and loses life. It draws nothing. Our code from what the module computes; checked against the
// emulated one by vlm_blitcheck's "framecheck".
#pragma once

#include <cstdint>

#include "vlm_params.h"   // Bus

namespace vlm_theta {

void Run(vlm_params::Bus& m, uint32_t fx);

}  // namespace vlm_theta
