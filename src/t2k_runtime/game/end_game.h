#pragma once
#include "cartridge_settings.h"
namespace tempest2000 {
void begin_game_over(GameMemory&);
bool advance_game_over(GameMemory&,CartridgeEeprom&);
uint32_t final_score_value(GameMemory&);
}
