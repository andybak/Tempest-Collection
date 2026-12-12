#include "elapsed_motion.h"
#include "basic_object_updates.h"
#include "integer_operations.h"
#include "enemy_generation.h"
#include "game_effects.h"
#include "flipper.h"
#include "pulsar.h"
#include "player_controls.h"
#include "fuseball.h"
#include "tanker.h"
#include "spike.h"
#include "spiker.h"
#include "mirror.h"
#include "enemy_droid.h"
#include "friendly_droid.h"
#include "head_to_head.h"
#include "player_initialization.h"
#include "world_update.h"
#include "powerups.h"
#include "bonus_gate.h"
#include <stdexcept>
#include <string>

namespace tempest2000 {
namespace {
constexpr uint16_t far_web_limit = 190; // Retail webz ($6e) + $50.
constexpr GameAddress shot_speed = 0xe870;

ConditionCodes mark_deleted(GameMemory& memory, GameAddress object, uint16_t kind,
                            bool extend) {
    memory.write_word(object + 50, kind);
    return moved_word(kind, extend);
}

ConditionCodes player_shot(GameMemory& memory, GameAddress object) {
    memory.write_word(object + 28, word_at_rate(memory,object,object+28,8).value);
    memory.write_byte(object + 41, add_byte(memory.read_byte(object + 41), 0x30).value);
    const auto advance = move_at_rate(memory,object,object+12,memory.read_long(shot_speed));
    memory.write_long(object + 12, advance.value);
    const auto flags = compare_word(memory.read_word(object + 12), far_web_limit, advance.flags.extend);
    if (signed_less(flags)) return flags;
    memory.write_long(memory.read_long(object + 24), 0);
    return mark_deleted(memory, object, 3, flags.extend);
}

ConditionCodes expanding_pixels(GameMemory& memory, GameAddress object) {
    const auto increment = memory.read_long(object + 20) << 1;
    const auto scale = move_at_rate(memory,object,object+42,increment);
    memory.write_long(object + 42, scale.value);
    const auto flags = compare_word(memory.read_word(object + 42), 64, scale.flags.extend);
    if (signed_less(flags)) return flags;
    memory.write_word(object + 54, 0);
    return mark_deleted(memory, object, 1, flags.extend);
}

ConditionCodes debris(GameMemory& memory, GameAddress object, uint16_t type) {
    if (type == 12)
        memory.write_byte(object + 41, add_byte(memory.read_byte(object + 41), 0x10).value);
    if (type != 35)
        memory.write_word(object + 36, word_at_rate(memory,object,object+36,-0x40).value);
    memory.write_long(object+12,subtract_at_rate(memory,object,object+12,1u<<16).value);
    memory.write_long(object + 4, move_at_rate(memory,object,object+4,memory.read_long(object + 20)).value);
    memory.write_long(object + 8, move_at_rate(memory,object,object+8,memory.read_long(object + 24)).value);
    const auto life = subtract_word(memory.read_word(object + 46), 1);
    memory.write_word(object + 46, life.value);
    // The branch is BPL, so use the actual N bit, including overflow cases.
    if (!life.flags.negative) return life.flags;
    return mark_deleted(memory, object, 1, life.flags.extend);
}
}

ConditionCodes move_down_web(GameMemory& memory, GameAddress object) {
    const auto position=move_at_rate(memory,object,object+12,2u<<16);
    memory.write_long(object+12,position.value);
    return compare_word(memory.read_word(object+12),far_web_limit,position.flags.extend);
}

ConditionCodes update_basic_object(GameMemory& memory, GameAddress object, uint16_t type,
                                   ConditionCodes incoming) {
    switch (type) {
    case 0: return incoming; // The actual rrts table entry.
    case 1: return player_shot(memory, object);
    case 2: return update_flipper(memory,object,incoming);
    case 3: {
        const auto size = subtract_word(memory.read_word(object + 42), 1);
        memory.write_word(object + 42, size.value);
        const auto angle = word_at_rate(memory,object,object+28,10);
        memory.write_word(object + 28, angle.value);
        const auto flags = compare_word(size.value, uint16_t(-2), angle.flags.extend);
        if (!signed_less(flags)) return flags;
        return mark_deleted(memory, object, 1, flags.extend);
    }
    case 4: return mark_deleted(memory, object, 3, incoming.extend);
    case 5: return update_tanker(memory,object,incoming);
    case 6: return update_spike(memory,object,incoming);
    case 7: return update_spiker(memory,object,incoming);
    case 8: return update_enemy_shot(memory,object);
    case 9: return update_fuseball(memory,object,incoming);
    case 10: case 12: case 35: return debris(memory, object, type);
    case 11: return update_pulsar(memory,object);
    case 13: {
        const auto flags = move_down_web(memory, object);
        if (signed_less(flags)) return flags;
        memory.write_word(object + 54, 40);
        memory.write_word(object + 34, 0);
        return moved_word(0, flags.extend);
    }
    case 14: {
        const auto flags = move_down_web(memory, object);
        if (signed_less(flags)) return flags;
        return mark_deleted(memory, object, 1, flags.extend);
    }
    case 15: return update_player_two(memory,object,incoming);
    case 16: return update_player_one(memory,object,incoming);
    case 17: return update_resurrecting_claw(memory,object,incoming);
    case 18: return update_departing_claw(memory,object,incoming);
    case 19: return update_travelling_claw(memory,object,incoming);
    case 20: return update_exploding_claw(memory,object,incoming);
    case 40: return update_waiting_claw(memory,object,incoming);
    case 21: return update_friendly_droid(memory,object,incoming);
    case 22: return expanding_pixels(memory, object);
    case 23: return update_pulsar_spark(memory,object,incoming);
    case 24: {
        const auto life = add_word(memory.read_word(object + 44), 1);
        memory.write_word(object + 44, life.value);
        const auto limit = memory.read_word(object + 34) == 13 ? 255 : 50;
        const auto flags = compare_word(life.value, uint16_t(limit), life.flags.extend);
        if (!signed_greater(flags)) return flags;
        return mark_deleted(memory, object, 1, flags.extend);
    }
    case 25: return update_powerup(memory,object,incoming);
    case 26: {
        const auto age = add_word(memory.read_word(object + 30), 3);
        memory.write_word(object + 30, age.value);
        const auto flags = compare_word(age.value, 30, age.flags.extend);
        if (!signed_greater(flags)) return flags;
        return mark_deleted(memory, object, 3, flags.extend);
    }
    case 27: return update_bonus_gate(memory,object,incoming);
    case 28: {
        const auto velocity = subtract_long(memory.read_long(object + 24), 0x8000);
        memory.write_long(object + 24, velocity.value);
        if (velocity.flags.negative) return expanding_pixels(memory, object);
        const auto flags = compare_word(memory.read_word(object + 12), far_web_limit,
                                        velocity.flags.extend);
        if (!signed_less(flags)) return expanding_pixels(memory, object);
        const auto position = move_at_rate(memory,object,object+12,velocity.value);
        memory.write_long(object + 12, position.value);
        return position.flags;
    }
    case 29: {
        if (!(memory.read_word(object + 32) & 0x8000)) {
            for (unsigned axis = 0; axis < 3; ++axis)
                memory.write_long(object + 4 + axis * 4,
                    move_at_rate(memory,object,object+4+axis*4,
                             memory.read_long(object + 16 + axis * 4)).value);
            memory.write_long(object + 20,
                add_long(memory.read_long(object + 20), memory.read_long(object + 28)).value);
            const auto life = subtract_word(memory.read_word(object + 32), 1);
            memory.write_word(object + 32, life.value);
            return life.flags;
        }
        const auto size = add_word(memory.read_word(object + 36), memory.read_word(object + 38));
        memory.write_word(object + 36, size.value);
        const auto flags = compare_word(size.value, 63, size.flags.extend);
        return signed_less(flags) ? flags : mark_deleted(memory, object, 1, flags.extend);
    }
    case 30: return update_head_to_head_claw(memory,object,incoming);
    case 31: {
        const auto roll = word_at_rate(memory,object,object+28,1);
        memory.write_word(object + 28, roll.value);
        return roll.flags;
    }
    case 32: return update_head_to_head_shot(memory,object,incoming);
    case 34: return update_head_to_head_ball(memory,object,incoming);
    case 33: return update_head_to_head_generator(memory,object);
    case 36: return update_mirror(memory,object);
    case 37: return update_reflected_shot(memory,object,false);
    case 38: return update_reflected_shot(memory,object,true);
    case 39: return update_enemy_droid(memory,object);
    default: throw std::runtime_error("Unreconstructed run_vex callback " + std::to_string(type));
    }
}
}
