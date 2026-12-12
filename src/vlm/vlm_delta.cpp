// delta: see vlm_delta.h. Arithmetic as the GPU's: 32-bit wrap-around, MULT = unsigned 16 x 16 of the low words.
#include "vlm_delta.h"

#include "vlm_geom.h"

namespace vlm_delta {
namespace {

constexpr uint32_t kInBuf = 0xF03F60;

uint32_t Sar(uint32_t v, int n) { return uint32_t(int32_t(v) >> n); }
uint32_t Mult(uint32_t a, uint32_t b) { return (a & 0xFFFF) * (b & 0xFFFF); }
uint32_t Abs(uint32_t v) { return (v & 0x80000000u) ? 0u - v : v; }
// A triangle wave over the field value's low 21 bits: 0 at the middle, $FFFFF / $100000 at the ends.
uint32_t Tri(uint32_t v) { return Abs((v & 0x1FFFFF) - 0xFFFFF); }

struct Delta {
  vlm_params::Bus& m;
  uint32_t fx, screen, mode;
  uint32_t table4 = 0;     // mode 4: the colour table (fx +$A4)
  bool invert = false;     // modes 2 / 4: the colour byte flipped (fx +$F4 & trig >> 8)

  uint32_t F(uint32_t o) { return m.R32(fx + o); }

  // The pixel at colour field (c7, c8): colour from both, intensity 64 + the second's triangle >> 13.
  uint16_t Pixel(uint32_t c7, uint32_t c8) {
    const uint32_t tx = Tri(c7), ty = Tri(c8);
    uint32_t col;
    if (mode == 4) col = (m.R8(table4 + (tx >> 12)) & 0xF0) | (m.R8(table4 + (ty >> 12)) >> 4);
    else col = ((tx >> 16) << 4) | (ty >> 16);
    if (invert) col ^= 0xFF;
    return uint16_t((col << 8) | ((ty >> 13) + 64));
  }

  uint32_t Origin(uint32_t half_w, uint32_t half_h) {
    const uint32_t x = (F(0x24) >> 16) - half_w, y = (F(0x28) >> 16) - half_h;
    // (the Jaguar's own: a 16 x 16 unsigned product, which wraps for a negative y)
    return screen + (vlm_geom::Row() == 0x300 ? Mult(y, 0x300) + (x << 1) : vlm_geom::At(x, y));
  }

  // Mode 0: the bitmap (fx +$98 >> 16 & 3 picks one of four from the list at [[in_buf]]): a header of two words,
  // longs per row - 1 and rows - 1, then the rows' bits, most significant first; a set bit is a pixel.
  void Bitmap() {
    const uint32_t f4 = F(0xF4);
    if (f4 && (F(0xF0) & f4) != f4) return;   // waits for its triggers
    const uint32_t bm = m.R32(m.R32(m.R32(kInBuf)) + 4 * ((F(0x98) >> 16) & 3));
    const uint32_t w = m.R16(bm), h = m.R16(bm + 2);
    const uint32_t dx7 = Sar(F(0xB8), 2), dx8 = Sar(F(0xBC), 2), dy7 = Sar(F(0xD8), 4), dy8 = Sar(F(0xDC), 4);
    uint32_t row = Origin(w << 4, h >> 1), r7 = F(0xE0), r8 = F(0xE4), p = bm + 4;
    for (uint32_t y = 0; y <= h; ++y, row += vlm_geom::Row(), r7 += dy7, r8 += dy8) {
      uint32_t a = row, c7 = r7, c8 = r8;
      for (uint32_t l = 0; l <= w; ++l, p += 4) {
        uint32_t bits = m.R32(p);
        for (int b = 0; b < 32; ++b, a += 2, bits <<= 1, c7 += dx7, c8 += dx8)
          if (bits & 0x80000000u) m.W16(a, Pixel(c7, c8));
      }
    }
  }

  // Modes 2 / 4: a filled rectangle, (fx +$84 >> 8 (mode 4: >> 7)) + 1 wide, (fx +$88 >> 8) + 1 high, centred.
  void Rectangle() {
    const uint32_t w = F(0x84) >> (mode == 4 ? 7 : 8), h = F(0x88) >> 8;
    const uint32_t f4 = F(0xF4);
    invert = f4 && (f4 & (F(0xF0) >> 8));
    table4 = F(0xA4);
    const uint32_t dx7 = Sar(F(0xB8), 2), dx8 = Sar(F(0xBC), 2), dy7 = Sar(F(0xD8), 4), dy8 = Sar(F(0xDC), 4);
    uint32_t row = Origin(w >> 1, h >> 1), r7 = F(0xE0), r8 = F(0xE4);
    for (uint32_t y = 0; y <= h; ++y, row += vlm_geom::Row(), r7 += dy7, r8 += dy8) {
      uint32_t a = row, c7 = r7, c8 = r8;
      for (uint32_t x = 0; x <= w; ++x, a += 2, c7 += dx7, c8 += dx8) m.W16(a, Pixel(c7, c8));
    }
  }

  // Mode 3: nothing drawn; the 68K gets the position (fx +$24, +$28 << 1, then the word 5) at [table + 8] + $C0
  // and a colour word at table - 4.
  void Hand() {
    const uint32_t table = m.R32(kInBuf), z = m.R32(table + 8) + 0xC0;
    m.W32(z, F(0x24));
    m.W32(z + 4, F(0x28) << 1);
    m.W16(z + 12, 5);
    const uint32_t col = ((Tri(F(0xE0)) >> 16) << 4) | (Tri(F(0xE4)) >> 16);
    m.W16(table - 4, uint16_t((col << 8) | (F(0x54) >> 8)));
  }
};

}  // namespace

bool Run(vlm_params::Bus& m, uint32_t fx, uint32_t screen, uint32_t mode) {
  Delta d{m, fx, screen, mode};
  switch (mode) {
    case 0: d.Bitmap(); return true;
    case 2: case 4: d.Rectangle(); return true;
    case 3: d.Hand(); return true;
    default: return false;
  }
}

}  // namespace vlm_delta
