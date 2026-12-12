#pragma once
#include "cartridge_settings.h"
#include "scene_transitions.h"

namespace tempest2000 {
enum class GameRoute { Playing, BeastlyUnlocked, TitleReset, DuelResult, GameOver };
GameRoute resume_after_campaign(GameMemory&);
GameRoute start_duel_rematch(GameMemory&);
GameRoute start_selected_game(GameMemory&);
GameRoute continue_after_life(GameMemory&);

enum class WebChoicePhase { Selecting, Fading, Playing, Reset };
struct WebChoice {
    uint16_t saved_solid_web;
    WebChoicePhase phase;
    MeltovisionRun fade;
};
WebChoice begin_web_choice(GameMemory&,uint16_t x_fraction,uint16_t y_fraction);
WebChoice begin_web_choice_after_menu(GameMemory&);
void advance_web_choice(GameMemory&,CartridgeEeprom&,WebChoice&);

enum class GameplayFrame { WaitingForDisplay, Published, LifeEnded, BonusRequested };
GameplayFrame resume_game_after_bonus(GameMemory&,CartridgeEeprom&,uint32_t saved_camera_depth);
void enter_gameplay_loop(GameMemory&);
GameplayFrame advance_gameplay_loop(GameMemory&,CartridgeEeprom&);
}
