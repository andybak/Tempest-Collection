#pragma once
#include "game_memory.h"
namespace tempest2000 {
void render_ox_ground_plane(GameMemory&,GameAddress framebuffer);
void render_ripple_warp(GameMemory&,GameAddress framebuffer,bool vertical);
void render_antelope_pattern(GameMemory&,GameAddress framebuffer,uint32_t selector);
void render_landscape(GameMemory&,GameAddress framebuffer,bool voxel);
void render_scale_rotate(GameMemory&,GameAddress framebuffer,bool history=false);
}
