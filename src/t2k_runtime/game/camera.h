#pragma once
#include "game_memory.h"
#include "condition_codes.h"
namespace tempest2000 {
ConditionCodes set_camera_targets(GameMemory&, bool force_two_players = false);
ConditionCodes move_camera(GameMemory&);
ConditionCodes straighten_camera_roll(GameMemory&, ConditionCodes);
}
