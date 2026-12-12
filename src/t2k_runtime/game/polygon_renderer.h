#pragma once
#include "game_memory.h"
namespace tempest2000 {
// Completed camel polygon storage effect. Selector 2 draws colour-interpolated
// triangles. The retail selector-1/default entry stops without drawing.
// Selectors 3/4 expand source pixels with shear/projection. Selector 5 throws.
void render_camel_polygon(GameMemory&,GameAddress framebuffer,uint32_t selector,bool particle_pixels=false);
// Completed horse selector 0 polygon-object pixels, using original signed
// vertex coordinates, per-face intensity and dynamic projection centres.
void render_solid_polygon_object(GameMemory&,GameAddress framebuffer,GameAddress claw=0);
void render_solid_web(GameMemory&,GameAddress framebuffer);
void render_xcamel_polygon(GameMemory&,GameAddress framebuffer,uint32_t selector);
}
