#pragma once
#include "object_lists.h"

namespace tempest2000 {
// Complete native implementations for the listed retail callbacks. Unported
// callback indices raise an error; they are never replaced with an empty action.
ConditionCodes update_basic_object(GameMemory&, GameAddress object, uint16_t type,
                                   ConditionCodes incoming);
ConditionCodes move_down_web(GameMemory&, GameAddress object);
}
