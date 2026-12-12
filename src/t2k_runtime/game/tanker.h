#pragma once
#include "game_memory.h"
#include "condition_codes.h"
namespace tempest2000 {
enum class TankerContents : uint16_t { flippers, fuseballs, pulsars };
ConditionCodes create_tanker(GameMemory&,TankerContents,ConditionCodes);
ConditionCodes create_tanker_with_shape(GameMemory&,uint32_t shape,uint16_t contents,ConditionCodes);
ConditionCodes maybe_super_flipper(GameMemory&,GameAddress object,uint16_t direction,ConditionCodes);
ConditionCodes release_tanker_contents(GameMemory&,GameAddress object,TankerContents);
ConditionCodes open_tanker(GameMemory&,GameAddress object,ConditionCodes);
ConditionCodes update_tanker(GameMemory&,GameAddress object,ConditionCodes);
}
