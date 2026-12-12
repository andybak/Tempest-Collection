#include "collision.h"
#include "integer_operations.h"
#include "random_table.h"
#include <stdexcept>

namespace tempest2000 {
namespace {
constexpr GameAddress zap_request = 0xca6c, zap_available = 0xca68;
constexpr GameAddress infinite_zap = 0xe9c6, head_to_head = 0xe99e;
constexpr GameAddress head_to_head_sign = 0xe9a0, solid_mode = 0xe414;
constexpr GameAddress bullet_table = 0xca6e, bullet_limit = 0xe396;

CollisionResult hit(GameAddress bullet, bool extend) {
    return {1, moved_word(1, extend), bullet};
}
CollisionResult stop_bullet(GameMemory& memory, GameAddress bullet, bool extend) {
    memory.write_long(memory.read_long(bullet + 24), 0);
    memory.write_word(bullet + 54, 4);
    return hit(bullet, extend);
}
CollisionResult splatter(GameMemory& memory, GameAddress bullet) {
    memory.write_long(memory.read_long(bullet + 24), 0);
    memory.write_long(bullet, uint32_t(-16));
    memory.write_word(bullet + 54, 26);
    memory.write_word(bullet + 30, 8);
    memory.write_word(bullet + 34, 1);
    const auto random = random_byte(memory, 0);
    memory.write_word(bullet + 46, uint16_t(random.value));
    return hit(bullet, random.flags.extend);
}
CollisionResult zap(GameMemory& memory, GameAddress target, GameAddress bullet,
                    bool extend) {
    if (!memory.read_word(infinite_zap)) memory.write_word(zap_request, 0xffff);
    memory.write_long(0xe862, memory.read_long(target + 4));
    memory.write_long(0xe866, memory.read_long(target + 8));
    memory.write_long(0xe86a, memory.read_long(target + 12));
    memory.write_word(0xe86e, 1);
    memory.write_word(0xe418, 4);
    return hit(bullet, extend);
}
}

CollisionResult collide(GameMemory& memory, GameAddress target, CollisionEntry entry,
                        GameAddress bullet, ConditionCodes incoming) {
    if (entry > CollisionEntry::stop_bullet) throw std::runtime_error("Unknown original collision entry");
    if (entry == CollisionEntry::force_zap)
        return zap(memory, target, bullet, incoming.extend);
    if (entry == CollisionEntry::splatter_bullet) return splatter(memory, bullet);
    if (entry == CollisionEntry::stop_bullet)
        return stop_bullet(memory, bullet, incoming.extend);
    if (entry == CollisionEntry::normal || entry == CollisionEntry::restricted_zap) {
        const auto request = memory.read_word(zap_request);
        if (request && !(request & 0x8000)
            && (entry != CollisionEntry::restricted_zap
                || !(memory.read_word(zap_available) & 0x8000)))
            return zap(memory, target, bullet, incoming.extend);
    }

    const auto lane = memory.read_word(target + 16);
    const auto depth = memory.read_word(target + 12);
    bool extend = incoming.extend;
    // DBRA examines limit+1 entries, including when the initial word is $ffff.
    const auto iterations = uint32_t(memory.read_word(bullet_limit)) + 1;
    for (uint32_t i = 0; i < iterations; ++i) {
        const auto candidate = memory.read_long(bullet_table + i * 4);
        if (!candidate) continue;
        bullet = candidate;
        if (memory.read_word(bullet + 16) != lane) continue;
        auto distance = subtract_word(memory.read_word(bullet + 12), depth);
        if (distance.flags.negative) distance = subtract_word(0, distance.value);
        extend = distance.flags.extend;
        if(memory.motion){
            const int64_t gap=int64_t(int32_t(memory.read_long(bullet+12)))-int32_t(memory.read_long(target+12));
            if(gap<=-(6<<16) || gap>=(6<<16))continue;
        }else if (!signed_less(compare_word(distance.value, 6, extend))) continue;
        if (entry == CollisionEntry::probe_bullets)
            return {lane, moved_word(1, extend), bullet};
        if (memory.read_word(head_to_head)) {
            memory.write_word(head_to_head_sign, memory.read_word(bullet + 36));
            return stop_bullet(memory, bullet, extend);
        }
        const bool ring = !signed_less(compare_word(memory.read_word(bullet + 34), 10, extend));
        const bool spike = memory.read_word(target + 54) == 6;
        const bool super_spike = memory.read_word(target + 20) != 0;
        if (ring) return spike && super_spike ? splatter(memory, bullet) : hit(bullet, extend);
        if (memory.read_word(solid_mode) && spike) {
            auto result = splatter(memory, bullet);
            if (super_spike) {
                result.value = 0;
                result.flags = moved_word(0, result.flags.extend);
            }
            return result;
        }
        return stop_bullet(memory, bullet, extend);
    }
    return {0, moved_word(0, extend), bullet};
}
}
