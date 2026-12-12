#pragma once
#include "game_memory.h"
#include <array>
namespace tempest2000 {
using BoltFractions = std::array<uint16_t,4>;
void draw_priority_objects(GameMemory&,bool duel,BoltFractions* fractions=nullptr);
}

