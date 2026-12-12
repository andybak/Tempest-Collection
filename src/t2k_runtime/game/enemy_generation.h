#pragma once
#include "game_memory.h"
#include "condition_codes.h"
namespace tempest2000 {
ConditionCodes fire_enemy_shot(GameMemory&,GameAddress parent,bool bypass_delay,ConditionCodes);
ConditionCodes spawn_flipper(GameMemory&,GameAddress child,GameAddress parent,ConditionCodes);
ConditionCodes create_flipper(GameMemory&,ConditionCodes);
enum class FlipperVariant : uint16_t { ordinary, super_two, super_three, beast };
ConditionCodes create_flipper_variant(GameMemory&,FlipperVariant,ConditionCodes);
ConditionCodes begin_flipper_turn(GameMemory&,GameAddress object,bool right);
ConditionCodes plan_flipper_turn(GameMemory&,GameAddress object,ConditionCodes);
ConditionCodes start_lane_transfer(GameMemory&,GameAddress object);
ConditionCodes advance_lane_transfer(GameMemory&,GameAddress object);
ConditionCodes generate_flipper_pair(GameMemory&,GameAddress object,ConditionCodes incoming = {});
ConditionCodes update_head_to_head_generator(GameMemory&,GameAddress object);
}
