#pragma once
#include "game_memory.h"

namespace tempest2000 {
// Evaluate continuous movement in a private scene at a fractional native tick.
// Discrete callbacks, palette keys, lifetimes and RNG belong to simulation time.
void advance_world_picture(GameMemory&,uint32_t fraction);
}
