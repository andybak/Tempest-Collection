#include "object_lists.h"
#include <bit>

namespace tempest2000 {
namespace {

uint32_t transfer_record(GameMemory& memory, GameAddress object, GameAddress previous,
                     GameAddress next, GameAddress destination_head,
                     GameAddress source_head, uint32_t previous_offset,
                     uint32_t next_offset) {
    // Preserve the original write order, including head-only and tail-only cases.
    if (previous == no_object) memory.write_long(source_head, next);
    else memory.write_long(previous + next_offset, next);
    if (next != no_object) memory.write_long(next + previous_offset, previous);

    const auto destination = memory.read_long(destination_head);
    if (destination == no_object) {
        memory.write_long(destination_head, object);
        memory.write_long(object + previous_offset, no_object);
        memory.write_long(object + next_offset, no_object);
        return no_object;
    } else {
        memory.write_long(object + previous_offset, no_object);
        memory.write_long(destination + previous_offset, object);
        memory.write_long(object + next_offset, destination);
        memory.write_long(destination_head, object);
        return object;
    }
}

ConditionCodes return_priority_to_free(GameMemory& memory, GameAddress object,
                                      ConditionCodes flags) {
    memory.write_long(object + PriorityLinks::previous, no_object);
    const auto free_head = memory.read_long(address::free_priority);
    memory.write_long(object + PriorityLinks::next, free_head);
    memory.write_long(address::free_priority, object);
    // Original precondition: at least one record remains in the free list.
    // Do not turn a violated precondition into an invented successful operation.
    memory.write_long(free_head + PriorityLinks::previous, object);
    return moved_long(object, flags.extend);
}

} // namespace

ConditionCodes initialize_objects(GameMemory& memory, ConditionCodes flags) {
    memory.write_long(address::active_objects, no_object);
    memory.write_word(address::free_object_counter, 63);
    memory.write_long(address::free_objects, address::objects);
    auto previous = no_object;
    for (uint32_t index = 0; index < 64; ++index) {
        const auto object = address::objects + index * ObjectLinks::stride;
        memory.write_word(object + ObjectLinks::deletion, 0xffff);
        memory.write_long(object + ObjectLinks::previous, previous);
        memory.write_long(object + ObjectLinks::next, object + ObjectLinks::stride);
        previous = object;
    }
    memory.write_long(previous + ObjectLinks::next, no_object);
    memory.write_word(address::spawn_capacity, 32);
    return moved_word(32, flags.extend);
}

ConditionCodes initialize_priorities(GameMemory& memory, ConditionCodes flags) {
    memory.write_long(address::active_priority, no_object);
    memory.write_long(address::free_priority, address::priority_records);
    auto previous = no_object;
    for (uint32_t index = 0; index < 64; ++index) {
        const auto object = address::priority_records + index * PriorityLinks::stride;
        memory.write_long(object + PriorityLinks::previous, previous);
        memory.write_long(object + PriorityLinks::next, object + PriorityLinks::stride);
        previous = object;
    }
    memory.write_long(previous + PriorityLinks::next, no_object);
    return moved_long(no_object, flags.extend);
}

ConditionCodes initialize_beasties(GameMemory& memory, ConditionCodes flags) {
    memory.write_word(address::beastie_count, 12);
    // DBRA starts at 12: the original initializes thirteen records.
    for (uint32_t index = 0; index < 13; ++index)
        memory.write_word(address::beasties + index * 64 + 12, 0xffff);
    return moved_word(0xffff, flags.extend);
}

ConditionCodes transfer_object(GameMemory& memory, GameAddress object, GameAddress previous,
                               GameAddress next, GameAddress destination_head,
                               GameAddress source_head, ConditionCodes flags) {
    transfer_record(memory, object, previous, next, destination_head, source_head,
                    ObjectLinks::previous, ObjectLinks::next);
    return moved_word(0, flags.extend); // Original MoveLink ends with CLR.W D0.
}

ConditionCodes transfer_priority(GameMemory& memory, GameAddress object, GameAddress previous,
                                 GameAddress next, GameAddress destination_head,
                                 GameAddress source_head, ConditionCodes flags) {
    const auto last_value = transfer_record(memory, object, previous, next, destination_head, source_head,
                                            PriorityLinks::previous, PriorityLinks::next);
    return moved_long(last_value, flags.extend);
}

ConditionCodes insert_object(GameMemory& memory, GameAddress object, ConditionCodes flags) {
    memory.write_word(object + ObjectLinks::deletion, 0);
    const auto previous = memory.read_long(object + ObjectLinks::previous);
    const auto next = memory.read_long(object + ObjectLinks::next);
    const auto count = memory.read_word(address::free_object_counter);
    memory.write_word(address::free_object_counter, uint16_t(count - 1));
    flags.extend = count == 0;
    return transfer_object(memory, object, previous, next, address::active_objects,
                           address::free_objects, flags);
}

ConditionCodes remove_object(GameMemory& memory, GameAddress object, ConditionCodes flags) {
    const auto previous = memory.read_long(object + ObjectLinks::previous);
    const auto next = memory.read_long(object + ObjectLinks::next);
    const auto count = memory.read_word(address::free_object_counter);
    memory.write_word(address::free_object_counter, uint16_t(count + 1));
    flags.extend = count == 0xffff;
    return transfer_object(memory, object, previous, next, address::free_objects,
                           address::active_objects, flags);
}

ConditionCodes insert_priority(GameMemory& memory, GameAddress object, GameAddress successor,
                               GameAddress tail, ConditionCodes flags) {
    const auto free_next = memory.read_long(object + PriorityLinks::next);
    memory.write_long(address::free_priority, free_next);
    memory.write_long(free_next + PriorityLinks::previous, no_object);

    if (successor == no_object) {
        if (tail == no_object) {
            memory.write_long(address::active_priority, object);
            memory.write_long(object + PriorityLinks::previous, no_object);
        } else {
            memory.write_long(tail + PriorityLinks::next, object);
            memory.write_long(object + PriorityLinks::previous, tail);
        }
        memory.write_long(object + PriorityLinks::next, no_object);
        return moved_long(no_object, flags.extend);
    }

    const auto previous = memory.read_long(successor + PriorityLinks::previous);
    if (previous == no_object) memory.write_long(address::active_priority, object);
    else memory.write_long(previous + PriorityLinks::next, object);
    memory.write_long(object + PriorityLinks::previous, previous);
    memory.write_long(successor + PriorityLinks::previous, object);
    memory.write_long(object + PriorityLinks::next, successor);
    return moved_long(successor, flags.extend);
}

ConditionCodes remove_first_priority(GameMemory& memory, GameAddress object,
                                     ConditionCodes flags) {
    const auto next = memory.read_long(object + PriorityLinks::next);
    memory.write_long(address::active_priority, next);
    if (std::bit_cast<int32_t>(next) >= 0)
        memory.write_long(next + PriorityLinks::previous, no_object);
    return return_priority_to_free(memory, object, flags);
}

ConditionCodes remove_last_priority(GameMemory& memory, GameAddress object,
                                    ConditionCodes flags) {
    const auto previous = memory.read_long(object + PriorityLinks::previous);
    if (std::bit_cast<int32_t>(previous) < 0)
        memory.write_long(address::active_priority, previous);
    else memory.write_long(previous + PriorityLinks::next, no_object);
    return return_priority_to_free(memory, object, flags);
}

} // namespace tempest2000
