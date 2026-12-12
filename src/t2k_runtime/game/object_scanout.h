#pragma once
#include "game_memory.h"
#include <array>
#include <span>

namespace tempest2000 {
using JaguarLine = std::array<uint16_t,720>;
// Measured on the configured retail raster with the bitmap filled across all
// 384 source columns. The OP can also run wider independent object-list tests.
constexpr unsigned cartridge_visible_width(bool pal){return pal?345:356;}
struct JaguarRgb { uint8_t red,green,blue; };
uint16_t offset_jaguar_colour(uint16_t base,uint16_t offset);
JaguarRgb decode_jaguar_colour(uint16_t cry);

using JaguarPalette = std::array<uint16_t,256>;

// Runs the unscaled bitmap, video-counter branch and stop objects emitted by the cartridge.
// The caller supplies the initial line buffer and the current vertical half-line count.
// Returns the resume address when a GPU object requests service, or zero on a stop.
GameAddress compose_jaguar_line(GameMemory&,GameAddress list,uint16_t vertical_counter,
                         const JaguarPalette&,JaguarLine&,int horizontal_offset=0);
// Scan a published game list over successive visible lines. Each line consumes
// the bitmap descriptor's data pointer and remaining height in Jaguar RAM.
void scan_jaguar_frame(GameMemory&, GameAddress list, uint16_t first_vc,
                       const JaguarPalette&, uint16_t background, unsigned width,
                       std::span<uint16_t> pixels,int horizontal_offset=0);

}
