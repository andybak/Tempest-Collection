#pragma once
#include "game_memory.h"
#include <array>
#include <optional>
namespace tempest2000 {
void draw_world(GameMemory&);
void update_scene_objects(GameMemory&);
void draw_scene_objects(GameMemory&);
void draw_web_selection(GameMemory&,bool show_beastly_prompt);
void draw_high_score_background(GameMemory&,float frame_fraction=0);
// dxshot uses the position provided by its caller. Its usual caller is the
// solid priority pass, which computes these three relative coordinates.
void draw_world_objects(GameMemory&,GameAddress first,
                        std::optional<std::array<uint32_t,3>> inherited_position={});
}

