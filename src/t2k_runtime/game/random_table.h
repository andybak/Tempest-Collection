#pragma once
#include "condition_codes.h"
#include "game_memory.h"

namespace tempest2000 {
struct RandomResult { uint32_t value; ConditionCodes flags; };
// Rannum changes only the low word of its result register. Keep the retained
// bits explicit until a caller's contract proves them irrelevant.
RandomResult random_byte(GameMemory&, uint32_t previous_value);
RandomResult random_scaled(GameMemory&, uint16_t upper_bound);
}
