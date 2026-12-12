#pragma once
#include "cartridge_boot.h"
#include "scene_transitions.h"
#include "title_screen.h"

namespace tempest2000 {
enum class MenuPhase { Choosing, GameFade, DuelFade, DisplayEnter, DisplayExit, RotaryReset, Finished };
struct GameModeMenu {
    MenuPhase phase=MenuPhase::Choosing;
    TitleAttractPhase input=TitleAttractPhase::ReleaseButtons;
    MeltovisionRun fade{};
    uint16_t saved_mode=0;
    uint16_t saved_web=0;
};
void apply_selected_mode(GameMemory&,bool duel);
GameModeMenu begin_game_mode_menu(GameMemory&);
void advance_game_mode_menu(GameMemory&,StartupDevices&,CartridgeEeprom&,GameModeMenu&);
}
