// gamma: see vlm_gamma.h.
#include "vlm_gamma.h"

#include "vlm_blit.h"
#include "vlm_plot.h"

namespace vlm_gamma {
namespace {

using namespace vlm_plot;
constexpr uint32_t kModels = 0xF03F78, kBuffers = 0xF03F7C, kScreen = 0xF03F40;
constexpr uint32_t kBufferStep = 0x3000, kRecord = 6;
constexpr uint32_t kLastLine = 0x13F;

uint32_t Sext16(uint32_t v) { return uint32_t(int32_t(int16_t(v))); }

struct Gamma {
  vlm_params::Bus& m;
  uint32_t fx;
  uint32_t F(uint32_t o) { return m.R32(fx + o); }

  // A vertex's records: one, or (fx +$A0 bit 16) the points of a small figure turned about it (as the plotter's
  // figure, but the phase does not step and the colour stays).
  uint32_t Store(uint32_t at, uint32_t x, uint32_t y, uint32_t word) {
    if (!(F(0xA0) & 0x10000)) {
      m.W16(at, uint16_t(x)), m.W16(at + 2, uint16_t(y)), m.W16(at + 4, uint16_t(word));
      return 1;
    }
    const uint32_t table = F(0xA4), phase = F(0x4C);
    uint32_t count = F(0x48), turn = F(0x78), ox = F(0xA8), oy = F(0xAC), n = 0;
    x -= Sar(ox, 16), y -= Sar(oy, 16);
    for (;;) {
      const uint32_t px = x, py = y;
      turn += phase;
      const uint32_t i = (turn >> 16) & 0xFF, f = (turn >> 8) & 0xFF;
      const uint32_t sine = Wave(m, table, i, f), cosine = Wave(m, table, (i + 64) & 0xFF, f);
      uint32_t nx = Sar(IMult(cosine, x) - IMult(y, sine), 15);
      uint32_t ny = Sar(IMult(cosine, y) + IMult(x, sine), 15);
      nx = Sar(IMult(F(0xB0), nx), 12) + Sar(ox, 16);
      ny = Sar(IMult(F(0xB0), ny), 12) + Sar(oy, 16);
      m.W16(at, uint16_t(nx)), m.W16(at + 2, uint16_t(ny)), m.W16(at + 4, uint16_t(word));
      at += kRecord, ++n;
      x = Sar(IMult(F(0xB4) + 0x1000, px), 12);
      y = Sar(IMult(F(0xC0) + 0x1000, py), 12);
      ox += F(0xC4), oy += F(0xC8);
      if (S(--count) < 0) break;
    }
    return n;
  }

  // The triangle fill's state: the two edges (a: the short one, 0 -> 1 then 1 -> 2; b: the long one, 0 -> 2), their x
  // (16.16) and intensity (8.24, << 8 from the fxobj) and steps a line; y << 16; the blitter's registers.
  uint32_t ax = 0, ai = 0, bx = 0, bi = 0, adx = 0, adi = 0, bdx = 0, bdi = 0, yy = 0;
  vlm_blit::Span span;

  void Spans(uint32_t lines, uint32_t pattern) {
    for (;;) {
      uint32_t l = ax, li = ai, r = bx, ri = bi;
      if (S(r - l) < 0) std::swap(l, r), std::swap(li, ri);
      const uint32_t w = ((r - l) >> 16) + 1, lx = Sar(l, 16);
      const uint32_t step = SDiv(ri - li, w);
      span.Pattern(pattern, pattern);
      uint32_t iinc = step;
      bool phrase = (w >> 4) != 0;
      if (phrase) {   // four intensities from the phrase's start (backed up to it), if that stays in range
        uint32_t i = li;
        for (uint32_t k = lx & 3; k; --k) i -= step;
        if (i >> 24) phrase = false;
        else {
          for (int p = 3; p >= 0; --p) span.Intensity(p, i), i += step;
          iinc = step << 2;
        }
      }
      if (!phrase) span.Intensity(0, li);
      span.a1_flags = phrase ? 0x4420 : 0x14420;
      span.iinc = iinc & 0xFFFFFF;
      if (S(yy) >= 0) {
        span.a1_pixel = (lx & 0xFFFF) | yy;
        span.count = w | 0x10000;
        vlm_blit::Gouraud(m, span);
      }
      yy += 0x10000;
      ax += adx, ai += adi, bx += bdx, bi += bdi;
      if (--lines == 0) break;
    }
  }

  // The triangle (x, y sign-extended words; intensities 8.24), filled from the top down to line $13F.
  void Triangle(uint32_t x0, uint32_t y0, uint32_t i0, uint32_t x1, uint32_t y1, uint32_t i1, uint32_t x2,
                uint32_t y2, uint32_t i2, uint32_t colour) {
    span.a1_base = m.R32(kScreen);
    span.a1_clip = 0x01800180;
    if (S(y1 - y0) < 0) std::swap(x0, x1), std::swap(y0, y1), std::swap(i0, i1);
    if (S(y2 - y0) < 0) std::swap(x0, x2), std::swap(y0, y2), std::swap(i0, i2);
    if (S(y2 - y1) < 0) std::swap(x1, x2), std::swap(y1, y2), std::swap(i1, i2);
    uint32_t n1 = y1 - y0 + 1, n2 = y2 - y1 + 1;
    const uint32_t n = y2 - y0 + 1;
    bdx = SDiv((x2 - x0) << 16, n), bdi = SDiv(i2 - i0, n);
    adx = SDiv((x1 - x0) << 16, n1), adi = SDiv(i1 - i0, n1);
    const uint32_t pattern = ((colour << 16) | colour) << 8;
    ax = bx = x0 << 16, ai = bi = i0;
    yy = y0;
    bool first = true;
    if (S(y0) < 0) {
      if (y1 == 0 || (S(y1) < 0 && S(y2) >= 0)) {   // the first part is all above: the long edge moves on
        const uint32_t t = n1 << 16;
        bx += Mul16(bdx, t), bi += Mul16(bdi, t);
        yy = 0;
        ax = x1 << 16, ai = i1;
        first = false;
      } else if (S(y1) > 0) {   // the first part starts above: both edges move on to line 0
        n1 = n1 + y0 + 1;
        const uint32_t t = (0u - y0) << 16;
        ax += Mul16(adx, t), ai += Mul16(adi, t);
        bx += Mul16(bdx, t), bi += Mul16(bdi, t);
        yy = 0;
      } else {
        return;   // all above
      }
    }
    if (first) {
      if (S(yy - kLastLine) >= 0) return;
      if (S(y1 - kLastLine) >= 0) {
        n1 -= y1 - kLastLine;
        if (S(n1) <= 0) return;
      }
      yy <<= 16;
      Spans(n1, pattern);
    }
    adx = SDiv((x2 - x1) << 16, n2), adi = SDiv(i2 - i1, n2);
    if (S(y1) < 0) {
      n2 = n2 + y1 + 1;
      const uint32_t t = (0u - y1) << 16;
      ax += Mul16(adx, t), ai += Mul16(adi, t);
      bx += Mul16(bdx, t), bi += Mul16(bdi, t);
    }
    if (S(y1 - kLastLine) >= 0) return;
    if (S(y2 - kLastLine) >= 0) {
      n2 -= y2 - kLastLine;
      if (S(n2) <= 0) return;
    }
    Spans(n2, pattern);
  }

  bool Run() {
    const uint32_t f4 = F(0xF4);
    if (f4 && (F(0xF0) & f4) != f4) return true;   // waits for its triggers
    const uint32_t table = F(0xA4), a = F(0x70) >> 16;
    const uint32_t sine = m.R8(table + (a & 0xFF)) - 0x80, cosine = m.R8(table + ((a + 64) & 0xFF)) - 0x80;
    const uint32_t sx = F(0x84) - 0x8000, sy = F(0x88) - 0x8000;
    const uint32_t model = m.R32(m.R32(kModels) + 4 * ((F(0x98) >> 16) & 7));
    uint32_t faces = m.R16(model);
    const uint32_t cx = m.R16(model + 2), cy = m.R16(model + 4);
    if (!faces) return false;
    uint32_t face = model + 6;
    const uint32_t verts = face + (faces << 4), buffers = m.R32(kBuffers);
    const uint32_t ox = Sar(F(0x24), 16), oy = Sar(F(0x28), 16);
    for (; faces; --faces, face += 16) {
      const uint32_t colour = uint32_t(m.R16(face)) << 8;
      uint32_t points = 0;
      for (uint32_t v = 0; v < 3; ++v) {
        const uint32_t idx = m.R16(face + 2 + 4 * v), word = colour | m.R16(face + 4 + 4 * v);
        const uint32_t dx = (m.R16(verts + 4 * idx) - cx) >> 4, dy = (m.R16(verts + 4 * idx + 2) - cy) >> 4;
        const uint32_t x = Sar(IMult(sx, dx), 11), y = Sar(IMult(sy, dy), 11);
        const uint32_t rx = Sar(IMult(cosine, x) + IMult(sine, 0u - y), 7) + ox;
        const uint32_t ry = Sar(IMult(cosine, y) + IMult(sine, x), 7) + oy;
        points = Store(buffers + v * kBufferStep, rx, ry, word);
      }
      for (uint32_t j = 0; j < points; ++j) {
        uint32_t xs[3], ys[3], is[3], first_word = 0;
        for (uint32_t v = 0; v < 3; ++v) {
          const uint32_t at = buffers + v * kBufferStep + j * kRecord;
          xs[v] = Sext16(m.R16(at)), ys[v] = Sext16(m.R16(at + 2));
          const uint32_t w = m.R16(at + 4);
          if (v == 0) first_word = w;
          is[v] = m.R32(fx + 0x54 + (w & 0x1C)) << 8;
        }
        Triangle(xs[0], ys[0], is[0], xs[1], ys[1], is[1], xs[2], ys[2], is[2], first_word >> 8);
      }
    }
    return true;
  }
};

}  // namespace

bool Run(vlm_params::Bus& m, uint32_t fx) {
  Gamma g{m, fx};
  return g.Run();
}

}  // namespace vlm_gamma
