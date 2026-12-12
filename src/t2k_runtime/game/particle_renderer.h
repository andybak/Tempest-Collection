#pragma once
#include "game_memory.h"
namespace tempest2000 {
void render_star_plane(GameMemory&,GameAddress framebuffer);
// Completed horse particle storage operations. Only selectors 1 and 2.
void render_horse_particles(GameMemory&,GameAddress framebuffer,uint32_t selector);
void render_xcamel_particles(GameMemory&,GameAddress framebuffer,uint32_t selector);
void render_starfield(GameMemory&,GameAddress framebuffer,bool matrix_program);
void render_ox_tunnel_arcs(GameMemory&,GameAddress framebuffer,uint16_t phase=0);
void render_ox_point_model(GameMemory&,GameAddress framebuffer);
void render_ox_sphere(GameMemory&,GameAddress framebuffer);
}
