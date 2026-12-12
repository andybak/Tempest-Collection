// The native VLM's screen geometry. The Jaguar's screens are 384 x 384 (16 bits a pixel, $300 bytes a row); for
// widescreen (vlm_engine) they become a wider canvas around the same coordinates: ex columns more on each side, ey
// rows more above and below, so logical (0, 0) stays where it was - mirrors, centres and the effects' own numbers
// unchanged - and logical x runs from -ex to 383 + ex. A screen's address is still its logical (0, 0); the rows are
// row bytes apart. ex = ey = 0: the Jaguar's own (every module checked exact against the emulator there).
#pragma once

#include <cstdint>

namespace vlm_geom {

struct Geom {
  int32_t ex = 0, ey = 0;   // extra columns each side / rows above and below (multiples of 4)
  uint32_t row = 0x300;     // bytes a row: (384 + 2 ex) * 2
};
inline Geom& G() {
  static Geom g;
  return g;
}
inline uint32_t Row() { return G().row; }
// A logical position's offset from the screen's address.
inline uint32_t At(uint32_t x, uint32_t y) { return uint32_t(int32_t(y) * int32_t(G().row) + int32_t(x) * 2); }
// x (or y) inside [-e, limit + e): the modules' "0 <= v < limit", widened.
inline bool InX(uint32_t v, uint32_t limit) {
  return int32_t(v + uint32_t(G().ex)) >= 0 && int32_t(v - limit - uint32_t(G().ex)) < 0;
}
inline bool InY(uint32_t v, uint32_t limit) {
  return int32_t(v + uint32_t(G().ey)) >= 0 && int32_t(v - limit - uint32_t(G().ey)) < 0;
}

}  // namespace vlm_geom
