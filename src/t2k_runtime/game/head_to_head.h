#pragma once
#include "game_memory.h"
#include "condition_codes.h"
namespace tempest2000 {
ConditionCodes create_head_to_head_ball(GameMemory&,ConditionCodes);
ConditionCodes create_head_to_head_generator(GameMemory&,uint16_t speed,ConditionCodes);
ConditionCodes update_head_to_head_ball(GameMemory&,GameAddress object,ConditionCodes);
ConditionCodes fire_head_to_head_shot(GameMemory&,GameAddress player,uint32_t velocity,ConditionCodes);
ConditionCodes update_head_to_head_shot(GameMemory&,GameAddress object,ConditionCodes);
ConditionCodes update_head_to_head_claw(GameMemory&,GameAddress object,ConditionCodes);
}
