#pragma once
#include "game_memory.h"
#include "condition_codes.h"
namespace tempest2000 {
ConditionCodes create_spiker(GameMemory&,ConditionCodes);
ConditionCodes select_spike(GameMemory&,GameAddress object);
ConditionCodes climb_spike(GameMemory&,GameAddress object);
ConditionCodes descend_spike(GameMemory&,GameAddress object);
ConditionCodes update_spiker(GameMemory&,GameAddress object,ConditionCodes);
}
