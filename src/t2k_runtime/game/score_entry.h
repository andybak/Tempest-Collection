#pragma once
#include "cartridge_settings.h"
namespace tempest2000 {
enum class ScorePrompt { Initials, Brag, Key };
void request_score_letters(GameMemory&,ScorePrompt);
void start_letter_selector(GameMemory&);
void update_letter_selector(GameMemory&,bool rotating);
bool draw_letter_selector(GameMemory&,CartridgeEeprom&);
}
