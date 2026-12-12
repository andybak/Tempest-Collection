#pragma once
#include "game_memory.h"
#include "condition_codes.h"
namespace tempest2000 {
ConditionCodes award_extra_life(GameMemory&,ConditionCodes);
ConditionCodes add_score_digits(GameMemory&,GameAddress score,uint16_t digit,uint16_t repeat,ConditionCodes);
ConditionCodes award_score(GameMemory&,uint16_t score_kind,ConditionCodes);
}
