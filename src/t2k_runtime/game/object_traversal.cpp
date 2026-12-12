#include "object_traversal.h"
#include <bit>
#include <stdexcept>

namespace tempest2000 {
namespace {
constexpr GameAddress locked = 0xe382;
constexpr GameAddress player_shots = 0xcac2;
constexpr GameAddress enemy_shots = 0xcac6;

void increment_word(GameMemory& memory, GameAddress address) {
    memory.write_word(address, uint16_t(memory.read_word(address) + 1));
}
ConditionCodes reclaim_for_draw(GameMemory& memory, GameAddress object, uint16_t kind,
                                ConditionCodes flags) {
    switch (kind) {
    case 1: increment_word(memory, address::spawn_capacity); break;
    case 2:
        increment_word(memory, enemy_shots);
        increment_word(memory, address::spawn_capacity);
        break;
    case 3:
        increment_word(memory, player_shots + (memory.read_word(object + 32) ? 2 : 0));
        break;
    default: throw std::runtime_error("Unresolved draw deletion handler");
    }
    memory.write_word(locked, 1);
    flags = remove_object(memory, object, flags);
    memory.write_word(locked, 0);
    return moved_word(0, flags.extend);
}
}

ConditionCodes reclaim_simple_object(GameMemory& memory, GameAddress object,
                                     ConditionCodes flags) {
    increment_word(memory, address::spawn_capacity);
    memory.write_word(locked, 1);
    flags = remove_object(memory, object, flags);
    memory.write_word(locked, 0);
    return moved_word(0, flags.extend);
}

ConditionCodes update_object_list(GameMemory& memory, ObjectCallbacks& callbacks,
                                  ConditionCodes flags) {
    auto object = memory.read_long(address::active_objects);
    while (object != no_object) {
        const auto deletion = memory.read_word(object + ObjectLinks::deletion);
        if (deletion & 0x8000) return moved_word(deletion, flags.extend);
        const auto raw_type = memory.read_word(object + 54);
        const auto type = uint16_t(raw_type & 0x8000 ? 0 : raw_type);
        if (type >= 41) throw std::runtime_error("Invalid run_vex index");
        // Valid callback indices shift without carry. Save next before calling:
        // callbacks are allowed to unlink the current object or change links.
        const auto next = memory.read_long(object + ObjectLinks::next);
        flags = callbacks.update(memory, object, type, moved_long(next, false));
        object = next;
    }
    return {flags.extend, false, true, false, false};
}

ConditionCodes draw_object_list(GameMemory& memory, GameAddress object,
                                ObjectCallbacks& callbacks, ConditionCodes flags) {
    while (object != no_object) {
        const auto deletion = memory.read_word(object + ObjectLinks::deletion);
        if (deletion) {
            const auto previous = memory.read_long(object + ObjectLinks::previous);
            const auto next = memory.read_long(object + ObjectLinks::next);
            // Original draw traversal hides the entry from an interrupted walk
            // before setting the marker and acquiring the list lock.
            if (std::bit_cast<int32_t>(previous) >= 0)
                memory.write_long(previous + ObjectLinks::next, next);
            memory.write_word(object + ObjectLinks::deletion, 0xffff);
            flags = reclaim_for_draw(memory, object, deletion, flags);
            object = next;
        } else {
            const auto raw_type = memory.read_word(object + 34);
            const auto next = memory.read_long(object + ObjectLinks::next);
            const GameMemory::RoleScope role(memory,role_for_draw_vex(raw_type & 0x8000 ? 8 : raw_type));
            if (raw_type & 0x8000)
                flags = callbacks.draw_pixel(memory, object, moved_long(next, flags.extend));
            else {
                if (raw_type >= 18) throw std::runtime_error("Invalid draw_vex index");
                flags = callbacks.draw(memory, object, raw_type, moved_long(next, false));
            }
            callbacks.wait_for_gpu();
            object = next;
        }
        memory.write_word(locked, 0);
        flags = moved_word(0, flags.extend);
    }
    return {flags.extend, false, true, false, false};
}
}
