#pragma once
#include "game_memory.h"
#include "condition_codes.h"

namespace tempest2000 {
enum class CollisionEntry : uint16_t {
    normal, restricted_zap, probe_bullets, bullets_only,
    force_zap, splatter_bullet, stop_bullet
};
struct CollisionResult {
    uint16_t value;
    ConditionCodes flags;
    GameAddress bullet;
};
CollisionResult collide(GameMemory&, GameAddress target, CollisionEntry,
                        GameAddress initial_bullet, ConditionCodes);
}
