#pragma once
#include "game_memory.h"
#include "condition_codes.h"
namespace tempest2000 {
ConditionCodes create_enemy_droid(GameMemory&,ConditionCodes);
ConditionCodes update_enemy_droid(GameMemory&,GameAddress object);
}
