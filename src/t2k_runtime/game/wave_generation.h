#pragma once
#include "game_memory.h"
#include "condition_codes.h"
namespace tempest2000 {
ConditionCodes initialize_wave(GameMemory&,GameAddress data,ConditionCodes);
ConditionCodes create_wave_enemy(GameMemory&,uint16_t kind,ConditionCodes);
ConditionCodes launch_wave_entry(GameMemory&,GameAddress entry,uint16_t kind,ConditionCodes);
ConditionCodes update_wave_generation(GameMemory&,ConditionCodes);
}
