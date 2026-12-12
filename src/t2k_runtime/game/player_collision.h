#pragma once
#include "game_memory.h"
#include "condition_codes.h"
namespace tempest2000 {
struct PlayerCollisionResult {
    uint16_t lane_or_miss;
    GameAddress player;
    ConditionCodes flags; // Original callers test Z; lane zero is not the hit convention.
};
PlayerCollisionResult check_player_collision(GameMemory&, GameAddress object,
                                            bool lane_only, ConditionCodes);
PlayerCollisionResult check_player_collision_at_lane(GameMemory&,GameAddress object,
                                                      uint16_t lane,ConditionCodes);
}
