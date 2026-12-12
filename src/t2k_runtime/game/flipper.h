#pragma once
#include "game_memory.h"
#include "condition_codes.h"
namespace tempest2000 {
ConditionCodes hit_head_to_head_player(GameMemory&,GameAddress player,ConditionCodes);
ConditionCodes catch_player(GameMemory&,GameAddress enemy,GameAddress player,ConditionCodes);
ConditionCodes turn_into_pulsar(GameMemory&,GameAddress object);
ConditionCodes update_flipper(GameMemory&,GameAddress object,ConditionCodes);
ConditionCodes convert_to_flipper(GameMemory&,GameAddress object,ConditionCodes);
}
