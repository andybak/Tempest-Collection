// epsilon: see vlm_epsilon.h.
#include "vlm_epsilon.h"

#include "vlm_plot.h"

namespace vlm_epsilon {
namespace {

using namespace vlm_plot;
constexpr uint32_t kInBuf = 0xF03F60;
constexpr uint32_t kPoint = 32;
constexpr uint32_t kGiveUp = 1u << 20;   // points scanned before calling a list endless

}  // namespace

bool Run(vlm_params::Bus& m, uint32_t fx, bool echoing) {
  Plotter p(m, fx);
  if (p.F(0xE8) > 3) return false;
  p.screen = p.F(0);
  p.size_scale = p.F(0xEC) >> 16;
  const uint32_t table = p.F(0xA4);
  // The three turns: c about z (fx +$70), a about x (fx +$7C), b about y (fx +$74 << 4); cosine = a quarter on.
  const uint32_t sin_a = WaveAt(m, table, p.F(0x7C)), cos_a = WaveAt(m, table, p.F(0x7C) + 0x400000);
  const uint32_t turn_b = p.F(0x74) << 4;
  const uint32_t sin_b = WaveAt(m, table, turn_b), cos_b = WaveAt(m, table, turn_b + 0x400000);
  const uint32_t sin_c = WaveAt(m, table, p.F(0x70)), cos_c = WaveAt(m, table, p.F(0x70) + 0x400000);
  const uint32_t list = m.R32(m.R32(m.R32(kInBuf) + 12) + 4 * ((p.F(0x98) >> 16) & 1));
  const uint32_t x0 = p.F(0x24) - 0xC00000, y0 = p.F(0x28) - 0xC00000, z0 = p.F(0x34);
  const uint32_t sx = p.F(0x84), sy = p.F(0x88), sz = p.F(0x6C);
  uint32_t life = p.F(0x54);
  uint32_t n = m.R32(list);
  // count + 1 live points (life word not 0) are drawn, however far that goes.
  if (S(n) >= 0) {
    uint32_t at = list + 4, scanned = 0;
    for (;; at += kPoint) {
      if (++scanned > kGiveUp) return false;
      const uint32_t x = IMult(sx, m.R16(at)) << 8, y = IMult(sy, m.R16(at + 4)) << 8;
      const uint32_t z = IMult(sz, m.R16(at + 8)) << 8;
      p.colour = m.R16(at + 12);
      life = m.R16(at + 14);
      if (!life) continue;
      const uint32_t x1 = Mul16(cos_c, x) - Mul16(sin_c, y), y1 = Mul16(sin_c, x) + Mul16(cos_c, y);
      const uint32_t z2 = Mul16(cos_a, z) - Mul16(sin_a, y1), y2 = Mul16(sin_a, z) + Mul16(cos_a, y1);
      const uint32_t x3 = Mul16(cos_b, x1) - Mul16(sin_b, z2), z3 = Mul16(sin_b, x1) + Mul16(cos_b, z2);
      const uint32_t depth = Sar(z3 + z0, 14);
      if (S(depth - 1) >= 0) {
        p.bright = life;
        p.Plot(Sar(SDiv(x3 + x0, depth), 7) + 0xC0, Sar(SDiv(y2 + y0, depth), 7) + 0xC0);
      }
      if (S(--n) < 0) break;
    }
  }
  if (!echoing) return true;
  m.W32(fx + 0x84, sx + Sar(p.F(0x38), 12));
  m.W32(fx + 0x88, sy + Sar(p.F(0x40), 12));
  m.W32(fx + 0x6C, sz + Sar(p.F(0x94), 12));
  m.W32(fx + 0x54, life + Sar(p.F(0x58) << 16, 19));   // (life = the last point's life word read)
  return true;
}

}  // namespace vlm_epsilon
