// The native VLM: the point plotter alpha and epsilon share (the same GPU routines in both modules) - a point
// mirrored up to eight ways or drawn as a small turning figure of its own, each image a pixel, a 2 x 2 dot or a filled
// square. Arithmetic as the GPU's: 32-bit wrap-around, MULT = unsigned 16 x 16 of the low words, IMULT = signed
// 16 x 16, comparisons on the sign of the 32-bit difference.
#pragma once

#include <cstdint>

#include "vlm_geom.h"
#include "vlm_params.h"   // Bus

namespace vlm_plot {

constexpr uint32_t kEdge = 382;   // the last coordinate a dot may start at (the screens are 384 wide; vlm_geom)

inline int32_t S(uint32_t v) { return int32_t(v); }
inline uint32_t Sar(uint32_t v, int n) { return uint32_t(int32_t(v) >> n); }
inline uint32_t Mult(uint32_t a, uint32_t b) { return (a & 0xFFFF) * (b & 0xFFFF); }
inline uint32_t IMult(uint32_t a, uint32_t b) { return uint32_t(int32_t(int16_t(a)) * int32_t(int16_t(b))); }
inline uint32_t Abs(uint32_t v) { return (v & 0x80000000u) ? 0u - v : v; }
inline uint32_t Mul16(uint32_t a, uint32_t b) {   // signed 16.16: |a| |b| >> 16, negated when the signs differ
  const uint32_t p = uint32_t((uint64_t(Abs(a)) * Abs(b)) >> 16);
  return ((a ^ b) & 0x80000000u) ? 0u - p : p;
}
// The GPU's divide (unsigned; a zero divisor gives $FFFFFFFF), signed by the dividend.
inline uint32_t SDiv(uint32_t x, uint32_t d) {
  const uint32_t q = d ? Abs(x) / d : 0xFFFFFFFFu;
  return (x & 0x80000000u) ? 0u - q : q;
}
// A colour byte from two 16.16 values: the nibbles |((v >> 16) & $1E) - 15| (bright at both ends), << 8.
inline uint32_t Colour(uint32_t a, uint32_t b) {
  const uint32_t n0 = Abs(((a >> 16) & 0x1E) - 15), n1 = Abs(((b >> 16) & 0x1E) - 15);
  return ((n0 << 4) | n1) << 8;
}
// The same from the low 21 bits: |(v & $1FFFFF) - $FFFFF| >> 16.
inline uint32_t Tri(uint32_t v) { return Abs((v & 0x1FFFFF) - 0xFFFFF); }
inline uint32_t Colour21(uint32_t a, uint32_t b) { return (((Tri(a) >> 16) << 4) | (Tri(b) >> 16)) << 8; }
// The wave table, interpolated: entry i, fraction f (0-255) toward entry i + 1; values about +-$8000.
inline uint32_t Wave(vlm_params::Bus& m, uint32_t table, uint32_t i, uint32_t f) {
  const uint32_t b0 = m.R8(table + i), b1 = m.R8(table + i + 1);
  return ((b0 - 0x80) << 8) + IMult(f, b1 - b0);
}
// ... at a 8.8 phase in bits 23-8 of v.
inline uint32_t WaveAt(vlm_params::Bus& m, uint32_t table, uint32_t v) {
  return Wave(m, table, (v >> 16) & 0xFF, (v >> 8) & 0xFF);
}

struct Plotter {
  vlm_params::Bus& m;
  uint32_t fx;
  uint32_t screen = 0;
  uint32_t colour = 0;      // r5: the colour byte << 8
  uint32_t bright = 0;      // r27: the intensity << 8 (the pixel's low byte = bright >> 8)
  uint32_t size_scale = 0;  // fx +$EC >> 16, the dot size per intensity (pixel kind 3)
  bool ok = true;

  Plotter(vlm_params::Bus& bus, uint32_t f) : m(bus), fx(f) {}
  uint32_t F(uint32_t o) { return m.R32(fx + o); }
  uint16_t Pixel() { return uint16_t((bright >> 8) | colour); }

  bool Inside(uint32_t x, uint32_t y) { return vlm_geom::InX(x, kEdge) && vlm_geom::InY(y, kEdge); }
  void Dot1(uint32_t x, uint32_t y) {
    if (!Inside(x, y)) return;
    m.W16(screen + vlm_geom::At(x, y), Pixel());
  }
  void Dot2(uint32_t x, uint32_t y) {
    if (!Inside(x, y)) return;
    const uint32_t a = screen + vlm_geom::At(x, y), row = vlm_geom::Row();
    const uint16_t p = Pixel();
    m.W16(a, p), m.W16(a + 2, p), m.W16(a + row + 2, p), m.W16(a + row, p);
  }
  // An n x n square centred on (x, y) (the blitter's pattern fill), only where it fits whole.
  void Square(uint32_t x, uint32_t y, uint32_t n) {
    const uint32_t room = kEdge - n, x0 = x - (n >> 1), y0 = y - (n >> 1);
    const uint32_t ex = uint32_t(vlm_geom::G().ex), ey = uint32_t(vlm_geom::G().ey);
    if (S(x0 + ex) < 0 || S(room + ex - x0) < 0 || S(y0 + ey) < 0 || S(room + ey - y0) < 0) return;
    const uint16_t p = Pixel();
    for (uint32_t r = 0; r < (n & 0xFFFF); ++r)
      for (uint32_t c = 0; c < (n & 0xFFFF); ++c)
        m.W16(screen + vlm_geom::At(uint32_t(int16_t(x0 + c)), uint32_t(int16_t(y0 + r))), p);
  }
  void Sized(uint32_t x, uint32_t y, uint32_t n) {
    if (n == 1) Dot1(x, y);
    else if (n == 2) Dot2(x, y);
    else Square(x, y, n);
  }
  // One image of a point, by the pixel kind (fx +$E8).
  void Put(uint32_t x, uint32_t y) {
    switch (F(0xE8)) {
      case 0: case 1: Dot2(x, y); break;
      case 2: Sized(x, y, (F(0xEC) >> 16) + 1); break;
      case 3: Sized(x, y, ((Mult(size_scale, bright) & 0x7F0000) >> 16) + 1); break;   // bigger when brighter
      default: ok = false; break;   // (the table has no entry: the GPU would jump to 0)
    }
  }
  // The mirror images (fx +$A0 bits 0-3: as it is, x mirrored, both, y mirrored; bits 4-7 the same of the point
  // transposed; bit 8 set = the first four only).
  void Mirrored(uint32_t x, uint32_t y) {
    uint32_t bits = F(0xA0);
    for (;;) {
      if (bits & 1) Put(x, y);
      x = kEdge - x;
      if (bits & 2) Put(x, y);
      y = kEdge - y;
      if (bits & 4) Put(x, y);
      x = kEdge - x;
      if (bits & 8) Put(x, y);
      const uint32_t t = kEdge - x;
      bits >>= 4;
      x = y, y = t;
      if (bits & 0x10) return;
      bits |= 0x100;
    }
  }
  // A point: mirrored as it is, or (fx +$A0 bit 16) a figure of its own around it - points turned by a phase
  // through the wave table, scaled, spiralling (each next point scaled again), with a colour that runs.
  void Plot(uint32_t x, uint32_t y) {
    if (!(F(0xA0) & 0x10000)) return Mirrored(x, y);
    const uint32_t saved = colour, table = F(0xA4);
    const uint32_t c = colour >> 8;
    uint32_t hi = (c >> 4) << 16, lo = (c & 0xF) << 16;
    uint32_t count = F(0x48), phase = F(0x4C), turn = F(0x78);
    const uint32_t step = F(0x50);
    uint32_t ox = F(0xA8), oy = F(0xAC);
    x -= Sar(ox, 16), y -= Sar(oy, 16);
    for (;;) {
      const uint32_t px = x, py = y;
      turn += phase;
      phase += step;
      const uint32_t i = (turn >> 16) & 0xFF, f = (turn >> 8) & 0xFF;
      const uint32_t sine = Wave(m, table, i, f), cosine = Wave(m, table, (i + 64) & 0xFF, f);
      uint32_t nx = Sar(IMult(cosine, x) - IMult(y, sine), 15);
      uint32_t ny = Sar(IMult(cosine, y) + IMult(x, sine), 15);
      const uint32_t scale = F(0xB0);
      nx = Sar(IMult(scale, nx), 12) + Sar(ox, 16);
      ny = Sar(IMult(scale, ny), 12) + Sar(oy, 16);
      colour = Colour(hi, lo);
      hi += F(0xB8), lo += F(0xBC);
      Mirrored(nx, ny);
      x = Sar(IMult(F(0xB4) + 0x1000, px), 12);
      y = Sar(IMult(F(0xC0) + 0x1000, py), 12);
      ox += F(0xC4), oy += F(0xC8);
      if (S(--count) < 0) break;
    }
    colour = saved;
  }
};

}  // namespace vlm_plot
