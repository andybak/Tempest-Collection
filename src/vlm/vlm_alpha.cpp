// alpha: see vlm_alpha.h. The plotting (mirrors, figures, dot kinds) is vlm_plot's, shared with epsilon.
#include "vlm_alpha.h"

#include "vlm_plot.h"

namespace vlm_alpha {
namespace {

using namespace vlm_plot;

struct Alpha : Plotter {
  Globals g;
  Alpha(vlm_params::Bus& bus, uint32_t f, const Globals& gl) : Plotter(bus, f), g(gl) { screen = g.screen; }

  // A 3D point (z 0-$1FF, far = small): divided by 4 z, about the centre (192, 192); dimmer with depth.
  void Project(uint32_t x, uint32_t y, uint32_t z) {
    z &= 0x1FF;
    bright = (0x1FF - z) << 7;
    x = Sar(SDiv(x, z << 2), 5) + 0xC0;
    y = Sar(SDiv(y, z << 2), 5) + 0xC0;
    Plot(x, y);
  }

  // Mode 0: a starfield - count + 1 stars from three LFSRs (taps $3500; x from 8, y from fx +$84, z from 15 each
  // run), each wrapped into a 512 cube moved by the camera (fx +$24 / +$28 / +$34 >> 16).
  void Mode0() {
    colour = Colour(F(0xE0), F(0xE4));
    const uint32_t cx = Sar(F(0x24), 12), cy = Sar(F(0x28), 12), cz = Sar(F(0x34), 12);
    size_scale = F(0xEC) >> 16;
    uint32_t a = 8, b = F(0x84), c = 15, n = F(0x80) >> 16;
    auto step = [](uint32_t& v) {
      const bool bit = v & 1;
      v >>= 1;
      if (bit) v ^= 0x3500;
    };
    for (;;) {
      step(a), step(b), step(c);
      uint32_t x = ((a + (cx >> 4)) & 0x1FF) - 0xFF, y = ((b + (cy >> 4)) & 0x1FF) - 0xFF;
      const uint32_t z = (c + (cz >> 4)) & 0x1FF;
      Project(x << 14, y << 14, z);
      if (!ok || S(--n) < 0) break;
    }
  }

  // Mode 2: a sheet - rows of count + 1 points (fx +$80 >> 16) stepping fx +$38 in x, centred, each raised by the
  // wave table (phase fx +$70, + fx +$74 a point, + fx +$CC a row) x fx +$88; the rows go back (z) by fx +$40
  // until z passes 0 or fx +$8C >> 16 + 1 rows are drawn. Colours run along a row (fx +$D8) and down (fx +$DC).
  void Mode2() {
    size_scale = F(0xEC) >> 16;
    const uint32_t amp = F(0x88), table = F(0xA4), dx = F(0x38), dz = F(0x40), count = F(0x80) >> 16;
    const uint32_t row_step = F(0xCC), point_step = F(0x74), ca0 = F(0xE0);
    uint32_t x0 = F(0x24) - 0xC00000, y0 = F(0x28) - 0xC00000, z = F(0x34), rows = F(0x8C) >> 16;
    x0 -= Sar(Mul16(dx, count << 16), 1);
    uint32_t phase = F(0x70), cb = F(0xE4);
    for (;;) {
      phase += row_step;
      const uint32_t row_phase = phase;
      cb += F(0xDC);
      uint32_t ca = ca0, x = x0;
      for (uint32_t n = count;; --n) {
        colour = Colour(ca, cb);
        ca += F(0xD8);
        const uint32_t i = (phase >> 16) & 0xFF, f = (phase >> 8) & 0xFF;
        const uint32_t b0 = m.R8(table + i), b1 = m.R8(table + i + 1);
        const uint32_t h = Sar(Mult(amp, (b0 << 8) + IMult(f, b1 - b0)), 8);
        Project(x, y0 + h, z >> 16);
        if (!ok) return;
        x += dx;
        phase += point_step;
        if (S(n - 1) < 0) break;
      }
      phase = row_phase;
      z -= dz;
      if (S(z) < 0 || S(--rows) < 0) break;
    }
  }

  // Mode 9: count + 1 points around (fx +$24, +$28), each at radius fx +$D4 along two wave lookups (y from the
  // phase at fx +$70 x (fx +$54 >> 12 + 1), x from the phase + fx +$7C x (fx +$58 >> 12 + 1)), the phase stepping
  // 2^24 / count; echo runs then move the radius, the colour and the size on.
  void Mode9() {
    const uint32_t k1 = (F(0x54) >> 12) + 1, k2 = (F(0x58) >> 12) + 1, table = F(0xA4);
    colour = Colour(F(0xE0), F(0xE4));
    const uint32_t cx = F(0x24), cy = F(0x28), offset = F(0x7C);
    uint32_t phase = F(0x70);
    const uint32_t count = Sar(F(0x80), 16), radius = F(0xD4);
    if (S(count) < 1 || S(Sar(radius, 16)) < 4) return;
    const uint32_t advance = 0x1000000u / count;
    for (uint32_t n = count;; --n) {
      const uint32_t dy = Mul16(Wave(m, table, Mult(phase >> 16, k1) & 0xFF, Mult(phase >> 8, k1) & 0xFF), radius);
      const uint32_t p2 = phase + offset;
      const uint32_t dx = Mul16(Wave(m, table, Mult(p2 >> 16, k2) & 0xFF, Mult(p2 >> 8, k2) & 0xFF), radius);
      bright = 0xFFFF;
      Plot((cx + dx) >> 16, (cy + dy) >> 16);
      if (!ok) return;
      phase += advance;
      if (S(n - 1) < 0) break;
    }
    if (!g.update) return;
    m.W32(fx + 0xD4, radius + Sar(F(0x40), 3));
    m.W32(fx + 0xE0, F(0xE0) + F(0xD8));
    m.W32(fx + 0xE4, F(0xE4) + F(0xDC));
    m.W32(fx + 0xEC, F(0xEC) + Sar(F(0x38), 7));
  }
};

}  // namespace

bool Run(vlm_params::Bus& m, uint32_t fx, const Globals& g) {
  Alpha a(m, fx, g);
  switch (g.mode) {
    case 0: a.Mode0(); break;
    case 2: a.Mode2(); break;
    case 9: a.Mode9(); break;
    default: return false;   // 1 (plots whatever the registers held: never used)
  }
  return a.ok;
}

}  // namespace vlm_alpha
