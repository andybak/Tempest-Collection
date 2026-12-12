#pragma once
#include "game_memory.h"
#include "condition_codes.h"
namespace tempest2000 {
ConditionCodes create_pulsar(GameMemory&,ConditionCodes);
ConditionCodes split_pulsar_at_top(GameMemory&,GameAddress object,ConditionCodes);
ConditionCodes update_pulsar(GameMemory&,GameAddress object);
}
