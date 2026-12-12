#pragma once
#include "game_memory.h"
#include "cartridge_settings.h"

namespace tempest2000 {
// The version screen retains the incoming high word of D0 as the fractional
// X position of its first bitmap. Normal reset supplies zero.
void prepare_version_screen(GameMemory&, uint16_t incoming_x_fraction);
void draw_title_feedback(GameMemory& m,uint32_t angle,bool history=false);
void prepare_beastly_result(GameMemory&);
void prepare_duel_result(GameMemory&);
// The cartridge waits for both the GPU and the blitter between these passes.
void draw_version_feedback_pass(GameMemory&);
void finish_version_logo_frame(GameMemory&);
void draw_version_logo_frame(GameMemory&);
uint16_t prepare_high_score_screen(GameMemory&,uint16_t incoming_x_fraction);
void build_ring_stars(GameMemory&,int scale);
void draw_credits_picture(GameMemory&,GameAddress callback,float frame_fraction);
void prepare_credits_screen(GameMemory&,uint16_t incoming_x_fraction);
void leave_high_score_screen(GameMemory&,uint16_t saved_web);
enum class VersionExit { HighScores, Options, Reset };
VersionExit leave_version_screen(GameMemory&);
enum class TitleAttractPhase { ReleaseButtons, AwaitSelection, Finished };
TitleAttractPhase begin_attract(GameMemory&);
TitleAttractPhase advance_attract(GameMemory&, CartridgeEeprom&, TitleAttractPhase);
}

