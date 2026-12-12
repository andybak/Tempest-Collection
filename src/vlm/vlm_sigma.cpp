// sigma: see vlm_sigma.h. Arithmetic as the GPU's: 32-bit wrap-around, MULT = unsigned 16 x 16 of the low words,
// IMULT = signed 16 x 16, comparisons on the sign of the 32-bit difference.
#include "vlm_sigma.h"

#include "vlm_geom.h"

namespace vlm_sigma {
namespace {

constexpr uint32_t kEdge = 382;
constexpr uint32_t kInBuf = 0xF03F60;

int32_t S(uint32_t v) { return int32_t(v); }
uint32_t Sar(uint32_t v, int n) { return uint32_t(int32_t(v) >> n); }
uint32_t Mult(uint32_t a, uint32_t b) { return (a & 0xFFFF) * (b & 0xFFFF); }
uint32_t IMult(uint32_t a, uint32_t b) { return uint32_t(int32_t(int16_t(a)) * int32_t(int16_t(b))); }
uint32_t Abs(uint32_t v) { return (v & 0x80000000u) ? 0u - v : v; }
uint32_t Sat16(uint32_t v) { return S(v) < 0 ? 0 : v > 0xFFFF ? 0xFFFF : v; }

uint32_t Colour(uint32_t a, uint32_t b) {
  const uint32_t n0 = Abs(((a >> 16) & 0x1E) - 15), n1 = Abs(((b >> 16) & 0x1E) - 15);
  return ((n0 << 4) | n1) << 8;
}

uint32_t Wave(vlm_params::Bus& m, uint32_t table, uint32_t i, uint32_t f) {
  const uint32_t b0 = m.R8(table + i), b1 = m.R8(table + i + 1);
  return ((b0 - 0x80) << 8) + IMult(f, b1 - b0);
}

struct Sigma {
  vlm_params::Bus& m;
  uint32_t fx;
  uint32_t screen = 0, kind = 0, size = 0, off_x = 0, off_y = 0;
  uint32_t colour = 0, bright = 0;
  uint32_t s72 = 0, s76 = 0;   // the mirror routine's saved point (GPU scratch $F03FC8 / $F03FCC)

  uint32_t F(uint32_t o) { return m.R32(fx + o); }
  uint16_t Pixel() { return uint16_t((bright >> 8) | colour); }

  bool Inside(uint32_t x, uint32_t y) { return vlm_geom::InX(x, kEdge) && vlm_geom::InY(y, kEdge); }
  void Dot(uint32_t x, uint32_t y, bool two) {
    if (!Inside(x, y)) return;
    const uint32_t a = screen + vlm_geom::At(x, y), row = vlm_geom::Row();
    const uint16_t p = Pixel();
    m.W16(a, p);
    if (two) m.W16(a + 2, p), m.W16(a + row + 2, p), m.W16(a + row, p);
  }
  // Kinds 2 / 3: an n x n square (n = fx +$88 >> 8 | 1), only where it fits whole.
  void Square(uint32_t x, uint32_t y) {
    const uint32_t n = size;
    if (n == 0) return Dot(x, y, false);
    if (n == 1) return Dot(x, y, true);
    const uint32_t room = kEdge - n, h = n >> 1, x0 = x - h, y0 = y - h;
    const uint32_t ex = uint32_t(vlm_geom::G().ex), ey = uint32_t(vlm_geom::G().ey);
    if (S(x0 + ex) < 0 || S(room + ex - x0) < 0 || S(y0 + ey) < 0 || S(room + ey - y0) < 0) return;
    const uint16_t p = Pixel();
    for (uint32_t r = 0; r < (n & 0xFFFF); ++r)
      for (uint32_t c = 0; c < (n & 0xFFFF); ++c)
        m.W16(screen + vlm_geom::At(uint32_t(int16_t(x0 + c)), uint32_t(int16_t(y0 + r))), p);
  }
  // One image: the point is remembered (the mirror works from it), then drawn moved by the offset (fx +$18 / +$1C).
  void Put(uint32_t x, uint32_t y) {
    s72 = x, s76 = y;
    x += off_x, y += off_y;
    if (kind == 0) Dot(x, y, false);
    else if (kind == 1) Dot(x, y, true);
    else Square(x, y);
  }
  // The mirror images by fx +$A0 bits 0-3 (as it is, x mirrored, then y, then x back), 4-7 the same transposed,
  // bit 8 = the first four only. Each image is made from the last one drawn: one skipped leaves the next made from
  // an earlier one, and the transpose holds only once something is drawn from it.
  void Mirrored(uint32_t x, uint32_t y) {
    uint32_t bits = F(0xA0);
    s72 = x, s76 = y;
    for (;;) {
      if (bits & 1) Put(x, y);
      if (bits & 2) Put(kEdge - s72, s76);
      if (bits & 4) Put(s72, kEdge - s76);
      if (bits & 8) Put(kEdge - s72, s76);
      x = s76, y = kEdge - s72;
      bits >>= 4;
      if (bits & 0x10) return;
      bits |= 0x100;
    }
  }
  // fx +$A0 bit 16: a figure of points turned through the wave table, scaled, spiralling (as alpha's).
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

  // 64 points, bin k at x = x0 + (63 - k) * spacing (fx +$EC >> 16), y = y0 - level >> 10; the level (bin << 2,
  // saturated) also brightens it and turns its figure (fx +$78 + level << 5 while it is drawn). The colour runs
  // from (fx +$E0, +$E4) by (fx +$DC, +$D8) >> 4 a point.
  void Run() {
    screen = F(0), kind = F(0xE8), size = (F(0x88) >> 8) | 1;
    off_x = (F(0x18) >> 16) - 0xC0, off_y = (F(0x1C) >> 16) - 0xC0;
    const uint32_t bins = m.R32(m.R32(kInBuf) + 28);
    const uint32_t step_a = Sar(F(0xD8), 4), step_b = Sar(F(0xDC), 4), turn = F(0x78);
    const uint32_t spacing = F(0xEC) >> 16;
    const uint32_t x0 = (F(0x24) >> 16) - (spacing << 5), y0 = (F(0x28) >> 16) - (spacing >> 1);
    uint32_t ca = F(0xE0), cb = F(0xE4);
    for (uint32_t i = 63, p = bins;; --i, p += 4) {
      const uint32_t level = Sat16(m.R32(p) << 2);
      const uint32_t y = y0 - ((level << 1) >> 11);
      m.W32(fx + 0x78, turn + (level << 5));
      colour = Colour(ca, cb);
      bright = Sat16(level << 3);
      cb += step_a, ca += step_b;
      Plot(Mult(i, spacing) + x0, y);
      if (i == 0) break;
    }
    m.W32(fx + 0x78, turn);
  }
};

}  // namespace

bool Run(vlm_params::Bus& m, uint32_t fx) {
  Sigma s{m, fx};
  if (m.R32(fx + 0xE8) > 3) return false;
  s.Run();
  return true;
}

}  // namespace vlm_sigma
