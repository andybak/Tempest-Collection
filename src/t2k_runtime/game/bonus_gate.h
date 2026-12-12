#pragma once
#include "game_memory.h"
#include "condition_codes.h"
namespace tempest2000 {
ConditionCodes apply_bonus_gate_effect(GameMemory&,uint16_t type,ConditionCodes,uint32_t preserved_input = 0);
ConditionCodes update_bonus_gate(GameMemory&,GameAddress object,ConditionCodes);
}
