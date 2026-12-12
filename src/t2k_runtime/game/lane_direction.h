#pragma once
#include "game_memory.h"
#include "condition_codes.h"
namespace tempest2000 {
struct LaneDirection {uint16_t value;ConditionCodes flags;};
LaneDirection choose_lane_direction(GameMemory&,GameAddress object,uint16_t target,ConditionCodes);
}
