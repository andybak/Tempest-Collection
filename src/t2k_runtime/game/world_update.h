#pragma once
#include "game_memory.h"
#include "condition_codes.h"
namespace tempest2000 {
ConditionCodes set_living_claw_callbacks(GameMemory&,uint16_t type,ConditionCodes);
ConditionCodes start_warp_audio(GameMemory&,ConditionCodes);
ConditionCodes begin_web_departure(GameMemory&,ConditionCodes);
ConditionCodes update_world_objects(GameMemory&,ConditionCodes);
ConditionCodes update_warp_audio(GameMemory&,bool upward,ConditionCodes);
ConditionCodes flush_sound_effects(GameMemory&,bool clear_running_flag,ConditionCodes);
ConditionCodes update_departing_claw(GameMemory&,GameAddress object,ConditionCodes);
ConditionCodes update_travelling_claw(GameMemory&,GameAddress object,ConditionCodes);
}
