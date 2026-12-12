#pragma once
#include "frame_interrupt.h"

namespace tempest2000 {
void advance_web_departure(GameMemory&);
void advance_hyperspace(GameMemory&);
void advance_web_approach(GameMemory&,FrameDevices&);
void update_warp_flash(GameMemory&,FrameDevices&);
void advance_exploding_player(GameMemory&);
void descend_with_capturing_flipper(GameMemory&);
void advance_captured_player(GameMemory&);
void advance_web_arrival(GameMemory&);
void advance_gameplay_frame(GameMemory&);
void update_game_frame_effects(GameMemory&,FrameDevices&);
void update_option_selector(GameMemory&);
void scroll_web_selection(GameMemory&,bool next);
void update_web_selection_input(GameMemory&);
uint8_t pulse_color(GameMemory&,uint8_t phase);
uint16_t paint_web(GameMemory&,bool psychedelic);
}
