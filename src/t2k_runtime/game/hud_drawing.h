#pragma once
#include "game_memory.h"
namespace tempest2000 {
void centered_text(GameMemory&,GameAddress text,GameAddress font,uint16_t y);
void draw_option_labels(GameMemory&);
void draw_option_menu(GameMemory&);
void draw_pause_overlay(GameMemory&);
void draw_demo_prompt(GameMemory&);
void draw_remaining_lives(GameMemory&);
void draw_score_overlay(GameMemory&);
void draw_active_message(GameMemory&);
void draw_pyramid(GameMemory&,uint16_t width,uint16_t height,uint16_t center_x,uint16_t center_y);
}

