// The native VLM: the picture the Jaguar shows of VLM's RAM - what the object processor makes of the 68K's object
// list in audio mode: the main object (the shown screen, 384 x 384 CRY, scaled by 2^skale: beta's word at
// $1AF06C) and the Jaguar logo (bank 10: a 1-bit 320 x 112 bitmap at the place delta's mode 3 gives, in the colour
// the 68K copies into the palette at each vertical blank). 326 x 240 as vlm.exe's emulated picture (the last two
// rows black). Colours: CRY -> RGB as the emulated Jaguar shows them - each colour byte's full-intensity RGB times
// the intensity >> 8 (measured from the emulator's picture of all 65536 values, vlm.exe --crytest). Our code;
// checked against the emulated picture (VLM_BLITCHECK: "piccheck").
#pragma once

#include <cstdint>

#include "vlm_params.h"   // Bus

namespace vlm_picture {

constexpr int kWidth = 326, kHeight = 240;

// CRY -> 0x00RRGGBB.
uint32_t CryToRgb(uint16_t cry);

// What the display does at each vertical blank: the logo's colour (clut_sha, $198C24, taken and cleared).
// The object list is built at a vertical blank for the next frame (skale, the logo's place), so those show one
// frame late; the screen pointer is put into the list being shown at once.
struct Display {
  struct Objects {
    uint16_t skale = 0, logo_mode = 0xFFFF, logo_x = 0, logo_y = 0;
    uint32_t logo_data = 0;
    uint16_t logo_colour = 0;   // palette entry $41 (CRY), set from clut_sha at the blank
  };
  Objects shown, built;
  // Widescreen: this many more columns of the screen on each side (the canvas must have them: vlm_geom).
  int side = 0;
  int Width() const { return kWidth + 2 * side; }
  void Blank(vlm_params::Bus& m);
  // The picture of the screen m shows now (GPU $F03F44), 0x00RRGGBB, Width() x kHeight.
  // screen: 0 = the one the GPU just finished ($F03F44), else that address.
  void Render(vlm_params::Bus& m, uint32_t* out, uint32_t screen = 0) const;
};

}  // namespace vlm_picture
