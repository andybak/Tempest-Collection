#pragma once
#include "game_memory.h"

namespace tempest2000 {
void prepare_web_selection(GameMemory&,uint16_t x_fraction,uint16_t y_fraction);
bool start_game_life(GameMemory&);
void refresh_level_selection(GameMemory&);
void set_up_web(GameMemory&);
void select_web_and_wave(GameMemory&);
}

