#pragma once
#include "game_memory.h"
#include "condition_codes.h"
namespace tempest2000 {
ConditionCodes prepare_resurrection(GameMemory&,GameAddress object,ConditionCodes);
ConditionCodes create_friendly_droid(GameMemory&,bool check_mode,ConditionCodes);
ConditionCodes begin_friendly_droid_movement(GameMemory&,GameAddress object,bool right);
ConditionCodes update_friendly_droid(GameMemory&,GameAddress object,ConditionCodes);
}
