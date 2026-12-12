#pragma once
#include "game_memory.h"
#include "condition_codes.h"
namespace tempest2000 {
ConditionCodes initialize_player_claw(GameMemory&,GameAddress object,uint16_t player,ConditionCodes);
ConditionCodes update_resurrecting_claw(GameMemory&,GameAddress object,ConditionCodes);
ConditionCodes update_waiting_claw(GameMemory&,GameAddress object,ConditionCodes);
ConditionCodes update_exploding_claw(GameMemory&,GameAddress object,ConditionCodes);
ConditionCodes update_secondary_claw(GameMemory&,GameAddress object);
}
