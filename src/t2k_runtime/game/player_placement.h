#pragma once
#include "game_memory.h"
#include "condition_codes.h"

namespace tempest2000 {
// Display-space destination of one interval between authored claw poses.
struct ClawPoseBlend {
    GameAddress vertices;
    double amount, sine, cosine, dx, dy;
    int mirror;
    bool swap_sides;
};
std::optional<ClawPoseBlend> next_claw_pose(GameMemory&,GameAddress claw,GameAddress shape,
                                           bool wire,bool reverse=false);
ConditionCodes select_claw_polygon(GameMemory&, GameAddress object);
ConditionCodes move_claw_on_web(GameMemory&, GameAddress object);
ConditionCodes update_claw_movement(GameMemory&, GameAddress object, uint32_t buttons);
}
