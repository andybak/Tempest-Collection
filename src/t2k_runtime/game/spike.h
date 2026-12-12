#pragma once
#include "game_memory.h"
#include "condition_codes.h"
namespace tempest2000 {
ConditionCodes create_spike(GameMemory&,uint16_t lane,GameAddress table_entry,ConditionCodes);
ConditionCodes update_spike(GameMemory&,GameAddress object,ConditionCodes);
}
