#pragma once
#include "game_memory.h"

namespace tempest2000 {
void apply_tracker_channel_effect(GameMemory&,GameAddress channel);
void initialize_module_tracker(GameMemory&,GameAddress module);
void advance_module_tracker(GameMemory&);
}
