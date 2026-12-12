#pragma once
#include "game_memory.h"
#include "condition_codes.h"
namespace tempest2000 {
ConditionCodes create_mirror(GameMemory&,ConditionCodes);
ConditionCodes update_mirror(GameMemory&,GameAddress object);
ConditionCodes update_reflected_shot(GameMemory&,GameAddress object,bool absorbs_shots);
}
