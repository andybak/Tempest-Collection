#pragma once
#include "game_memory.h"
#include "condition_codes.h"
namespace tempest2000 {
ConditionCodes spawn_fuseball(GameMemory&,GameAddress child,GameAddress parent,ConditionCodes);
ConditionCodes create_fuseball(GameMemory&,ConditionCodes);
ConditionCodes begin_fuseball_crossing(GameMemory&,GameAddress object,bool right,ConditionCodes);
ConditionCodes update_fuseball(GameMemory&,GameAddress object,ConditionCodes);
}
