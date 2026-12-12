#pragma once
#include "game_memory.h"
#include "condition_codes.h"
namespace tempest2000 {
ConditionCodes fire_player_shot(GameMemory&,GameAddress player,uint16_t owner,ConditionCodes);
ConditionCodes fire_player_shot_with_shape(GameMemory&,GameAddress player,uint16_t owner,uint32_t shape,ConditionCodes);
ConditionCodes update_primary_controls(GameMemory&,GameAddress player,ConditionCodes);
ConditionCodes update_player_one(GameMemory&,GameAddress player,ConditionCodes);
ConditionCodes update_player_two(GameMemory&,GameAddress player,ConditionCodes);
}
