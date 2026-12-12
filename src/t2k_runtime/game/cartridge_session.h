#pragma once
#include "game_mode_menu.h"
#include "gameplay_session.h"
#include "startup_tables.h"
#include "score_entry.h"
#include "bonus_course.h"

namespace tempest2000 {
enum class CartridgeScene {
    Reset, Version, VersionFade, HighScores, HighScoreFade, Menu, LevelChoice, Playing, Bonus,
    EraseRelease, EraseConfirmation, Credits, CreditsFade, ResetFade, LetterRelease, Letters, LetterFade, GameOver, DuelResult, DuelResultFade, DuelIntroFade, BeastlyFade, BeastlyUnlocked
};
struct CartridgeSession {
    CartridgeScene scene=CartridgeScene::Reset;
    TitleAttractPhase input{};
    MeltovisionRun fade{};
    uint16_t saved_web=0;
    bool scores_after_game=false;
    unsigned score_rank=10;
    ScorePrompt prompt=ScorePrompt::Initials;
    BonusCourse bonus{};
    GameModeMenu menu{};
    WebChoice choice{};
};
// Returning from these functions leaves the foreground at a device wait or scene boundary.
void reset_cartridge_session(GameMemory&,CartridgeSession&);
void boot_cartridge_session(GameMemory&,StartupDevices&,CartridgeEeprom&,CartridgeSession&);
void advance_cartridge_session(GameMemory&,StartupDevices&,FrameDevices&,CartridgeEeprom&,CartridgeSession&);
}
