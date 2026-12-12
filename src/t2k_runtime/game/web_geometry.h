#pragma once
#include "game_memory.h"
#include "condition_codes.h"
#include <array>

namespace tempest2000 {
enum class WebQuery : uint16_t { current_lane, left_lane, right_lane, explicit_lane, coordinates_only };
struct WebCoordinates {
    // Original word precision, including wrap before halving each edge vector.
    std::array<uint16_t, 6> words; // endpoint XY pairs, midpoint XY
    ConditionCodes flags;
};
WebCoordinates query_web(GameMemory&, GameAddress object, WebQuery, uint16_t requested_lane);
WebCoordinates place_on_web(GameMemory&, GameAddress object);
}
