#include "player_collision.h"
#include "integer_operations.h"
#include <stdexcept>

namespace tempest2000 {
namespace {
constexpr GameAddress first_claw = 0xcb08, head_to_head = 0xe99e, player_count = 0xe384;
}
namespace {
PlayerCollisionResult check_collision(GameMemory& memory, GameAddress object,
                                       bool lane_only, uint16_t lane, ConditionCodes incoming) {
    auto player = memory.read_long(first_claw);
    if (!lane_only && memory.read_word(head_to_head)) {
        if (!signed_less(compare_word(memory.read_word(object + 12), 110, incoming.extend)))
            player = memory.read_long(player + 56);
        return {lane, player, compare_word(lane, memory.read_word(player + 16), incoming.extend)};
    }
    auto remaining = memory.read_word(player_count);
    if (remaining != 1 && remaining != 2)
        throw std::runtime_error("Invalid original player count in collision query");
    bool extend = incoming.extend;
    while (true) {
        if (memory.read_word(player + 52) && lane == memory.read_word(player + 16)) {
            if (lane_only) {
                const auto flags = compare_word(memory.read_word(player + 12), 30, extend);
                if (!signed_less(flags)) return {lane, player, moved_word(0, extend)};
                // The retail branch targets the normal-query continuation, not
                // oclnxt. Any following player is checked by depth separation.
                lane_only = false;
            } else {
                auto distance = subtract_word(memory.read_word(object + 12), memory.read_word(player + 12));
                if (distance.flags.negative) distance = subtract_word(0, distance.value);
                extend = distance.flags.extend;
                const auto gap=int64_t(int32_t(memory.read_long(object+12)))-int32_t(memory.read_long(player+12));
                const bool touching=memory.motion?(gap>=-(2<<16) && gap<=(2<<16))
                    :!signed_greater(compare_word(distance.value,2,extend));
                if (touching)
                    return {lane, player, moved_word(0, extend)};
            }
        }
        const auto next = subtract_word(remaining, 1);
        remaining = next.value;
        extend = next.flags.extend;
        if (!remaining) return {1, player, moved_word(1, extend)};
        player = memory.read_long(player + 56);
    }
}
}
PlayerCollisionResult check_player_collision(GameMemory& memory,GameAddress object,
                                              bool lane_only,ConditionCodes incoming) {
    return check_collision(memory,object,lane_only,memory.read_word(object+16),incoming);
}
PlayerCollisionResult check_player_collision_at_lane(GameMemory& memory,GameAddress object,
                                                      uint16_t lane,ConditionCodes incoming) {
    return check_collision(memory,object,false,lane,incoming);
}
}
