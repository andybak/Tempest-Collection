// The native VLM: gamma, the GPU module that draws filled polygons - a model (one of eight at [$F03F78]: faces of
// three vertex indices, each with a colour and an intensity choice, and the vertices) scaled and turned about its
// centre, each vertex optionally spread into a small turning figure of its own; every triangle filled line by line
// with Gouraud shading on the blitter (vlm_blit::Gouraud), clipped to the 384 x 320 picture. The vertices go through
// three buffers at [$F03F7C] (+$3000 apart). Our code from what the module computes; checked against the emulated one
// by vlm_blitcheck's "framecheck" (and each span by "gourdcheck").
#pragma once

#include <cstdint>

#include "vlm_params.h"   // Bus

namespace vlm_gamma {

// One run on the fxobj at fx. False = a model with no faces (the GPU would loop 2^32 times; nothing done).
bool Run(vlm_params::Bus& m, uint32_t fx);

}  // namespace vlm_gamma
