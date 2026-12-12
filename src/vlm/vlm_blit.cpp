// The blits: see vlm_blit.h.
#include "vlm_blit.h"

#include <algorithm>

#include "vlm_geom.h"

namespace vlm_blit {
namespace {

// The window width a flags word gives (the Jaguar's 6-bit width: 4 + mantissa, << exponent, / 4).
uint32_t Width(uint32_t flags) {
  const uint32_t w6 = (flags >> 9) & 0x3F, e = w6 >> 2, mant = w6 & 3;
  return ((4 | mant) << e) >> 2;
}

// A screen (a 384-pixel window) is the canvas in widescreen (vlm_geom): its row, and the clip widened.
uint32_t Pitch(uint32_t flags) {
  const uint32_t w = Width(flags);
  return w == 384 ? vlm_geom::Row() / 2 : w;
}
bool Clipped(uint16_t x, uint16_t y, uint16_t clipw, uint16_t cliph) {
  const auto& g = vlm_geom::G();
  if (!g.ex && !g.ey) return x >= clipw || y >= cliph;   // (the Jaguar's own: unsigned)
  return int16_t(x) < -g.ex || int16_t(x) >= clipw + g.ex || int16_t(y) < -g.ey || int16_t(y) >= cliph + g.ey;
}

}  // namespace

void Execute(vlm_params::Bus& m, const vlm_beta::Blit& b) {
  const uint32_t cmd = b.cmd;
  const bool copy = cmd & 0x800;   // DSTA2: A1 is the source, A2 the destination; else A1 is filled
  const uint32_t f1 = b.a1_flags, f2 = b.a2_flags;
  const uint32_t b1 = b.a1_base & 0xFFFFF8, b2 = b.a2_base & 0xFFFFF8;
  const uint32_t w1 = Pitch(f1), w2 = Pitch(f2), m1 = (f1 >> 16) & 3, m2 = (f2 >> 16) & 3;
  const uint16_t clipw = uint16_t(b.a1_clip), cliph = uint16_t(b.a1_clip >> 16);
  uint16_t ax = uint16_t(b.a1_pixel), ay = uint16_t(b.a1_pixel >> 16);
  uint16_t afx = uint16_t(b.a1_fpixel), afy = uint16_t(b.a1_fpixel >> 16);
  const uint16_t ix = uint16_t(b.a1_inc), iy = uint16_t(b.a1_inc >> 16);
  const uint16_t ifx = uint16_t(b.a1_finc), ify = uint16_t(b.a1_finc >> 16);
  const uint16_t sx = uint16_t(b.a1_step), sy = uint16_t(b.a1_step >> 16);
  const uint16_t sfx = uint16_t(b.a1_fstep), sfy = uint16_t(b.a1_fstep >> 16);
  uint16_t bx = uint16_t(b.a2_pixel), by = uint16_t(b.a2_pixel >> 16);
  const uint16_t bsx = uint16_t(b.a2_step), bsy = uint16_t(b.a2_step >> 16);
  const uint32_t n = b.count & 0xFFFF, lines = b.count >> 16;
  const int ishade = int8_t(b.iinc >> 16);   // the shade: IINC's integer byte, added to the intensity
  const bool clip = cmd & 0x40, shade = cmd & 0x40000000;
  for (uint32_t l = 0; l < lines; ++l) {
    for (uint32_t i = 0; i < n; ++i) {
      const uint32_t a1 = b1 + (uint32_t(int16_t(ay)) * w1 + uint32_t(int16_t(ax))) * 2;
      if (!copy) {
        m.W16(a1, uint16_t(b.patd));
      } else if (!(clip && Clipped(ax, ay, clipw, cliph))) {
        uint16_t v = m.R16(a1);
        if (shade) v = uint16_t((v & 0xFF00) | std::clamp(int(v & 0xFF) + ishade, 0, 255));
        m.W16(b2 + (uint32_t(int16_t(by)) * w2 + uint32_t(int16_t(bx))) * 2, v);
      }
      if (m1 == 3) {
        const uint32_t fx = uint32_t(afx) + ifx, fy = uint32_t(afy) + ify;
        afx = uint16_t(fx), afy = uint16_t(fy);
        ax = uint16_t(ax + ix + (fx >> 16)), ay = uint16_t(ay + iy + (fy >> 16));
      } else {
        ax = uint16_t(ax + 1);
      }
      bx = uint16_t(bx + 1);
    }
    // Phrase mode: the pointer moves a phrase (4 pixels) at a time, so a line ends on the next phrase boundary.
    if (m1 == 0) ax = uint16_t((ax + 3) & ~3u);
    if (m2 == 0) bx = uint16_t((bx + 3) & ~3u);
    if (cmd & 0x100) {   // UPDA1F
      const uint32_t fx = uint32_t(afx) + sfx, fy = uint32_t(afy) + sfy;
      afx = uint16_t(fx), afy = uint16_t(fy);
      ax = uint16_t(ax + (fx >> 16)), ay = uint16_t(ay + (fy >> 16));
    }
    if (cmd & 0x200) ax = uint16_t(ax + sx), ay = uint16_t(ay + sy);       // UPDA1
    if (cmd & 0x400) bx = uint16_t(bx + bsx), by = uint16_t(by + bsy);     // UPDA2
  }
}

void Gouraud(vlm_params::Bus& m, const Span& s) {
  const uint32_t base = s.a1_base & 0xFFFFF8, w = Pitch(s.a1_flags), mode = (s.a1_flags >> 16) & 3;
  const uint16_t clipw = uint16_t(s.a1_clip), cliph = uint16_t(s.a1_clip >> 16);
  const uint16_t x0 = uint16_t(s.a1_pixel), y = uint16_t(s.a1_pixel >> 16);
  const uint32_t n = s.count & 0xFFFF;
  auto reg = [&](uint32_t p) {
    return uint32_t((s.patd >> (16 * p)) & 0xFF) << 16 | uint32_t((s.srcd >> (16 * p)) & 0xFFFF);
  };
  for (uint32_t k = 0; k < n; ++k) {
    const uint16_t x = uint16_t(x0 + k);
    uint32_t i, p;
    if (mode == 0) {   // phrase mode: the phrase's leftmost pixel is pixel 3; + IINC a phrase
      p = 3 - (x & 3);
      i = reg(p) + ((uint32_t(x) - (x0 & ~3u)) >> 2) * s.iinc;
    } else {
      p = 0;
      i = reg(0) + k * s.iinc;
    }
    if (Clipped(x, y, clipw, cliph)) continue;
    const uint16_t colour = uint16_t(s.patd >> (16 * p)) & 0xFF00;
    m.W16(base + (uint32_t(y) * w + x) * 2, uint16_t(colour | ((i >> 16) & 0xFF)));
  }
}

}  // namespace vlm_blit
