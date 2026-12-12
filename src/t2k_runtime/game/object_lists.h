#pragma once
#include "condition_codes.h"
#include "game_memory.h"

namespace tempest2000 {

// Original records have several type-dependent overlays. Only the fields
// owned by list management are named here; other bytes are left untouched.
struct ObjectLinks {
    static constexpr uint32_t stride = 64;
    static constexpr uint32_t deletion = 50;
    static constexpr uint32_t previous = 56;
    static constexpr uint32_t next = 60;
};
struct PriorityLinks {
    static constexpr uint32_t stride = 16;
    static constexpr uint32_t previous = 4;
    static constexpr uint32_t next = 8;
};

ConditionCodes initialize_objects(GameMemory&, ConditionCodes);
ConditionCodes initialize_priorities(GameMemory&, ConditionCodes);
ConditionCodes initialize_beasties(GameMemory&, ConditionCodes);
ConditionCodes transfer_object(GameMemory&, GameAddress object, GameAddress previous,
                               GameAddress next, GameAddress destination_head,
                               GameAddress source_head, ConditionCodes);
ConditionCodes transfer_priority(GameMemory&, GameAddress object, GameAddress previous,
                                 GameAddress next, GameAddress destination_head,
                                 GameAddress source_head, ConditionCodes);
ConditionCodes insert_object(GameMemory&, GameAddress object, ConditionCodes);
ConditionCodes remove_object(GameMemory&, GameAddress object, ConditionCodes);
// The original insertion inserts before successor, or appends after tail if
// successor is the sentinel. It consumes the first free priority record.
ConditionCodes insert_priority(GameMemory&, GameAddress object, GameAddress successor,
                               GameAddress tail, ConditionCodes);
ConditionCodes remove_first_priority(GameMemory&, GameAddress object, ConditionCodes);
ConditionCodes remove_last_priority(GameMemory&, GameAddress object, ConditionCodes);

} // namespace tempest2000
