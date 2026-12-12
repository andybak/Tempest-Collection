// The feedback module ("beta"): see vlm_beta.h. Arithmetic as the Jaguar GPU does it: 32-bit wrapping, MULT = the
// low 16 bits of each unsigned, IMULT signed, DIV unsigned 32 / 32, the module's own signed 16.16 multiply.
#include "vlm_beta.h"

#include "vlm_geom.h"

#include <cstdio>
#include <cstdlib>

namespace vlm_beta {
namespace {

constexpr uint32_t kSize = 384;   // the screens: 384 x 384 at 16 bits a pixel

uint32_t Abs(uint32_t v) { return (v & 0x80000000u) ? 0u - v : v; }

// The module's signed 16.16 product: |a| |b| >> 16 (mod 2^32), negated when exactly one of them is negative.
uint32_t Mul16(uint32_t a, uint32_t b) {
  const bool neg = ((a >> 31) ^ (b >> 31)) & 1;
  const uint32_t p = uint32_t((uint64_t(Abs(a)) * Abs(b)) >> 16);
  return neg ? 0u - p : p;
}

// Signed by divisor: |x| / d, negated when x is negative.
uint32_t Div(uint32_t x, uint32_t d) {
  const uint32_t q = d ? Abs(x) / d : 0;
  return (x & 0x80000000u) ? 0u - q : q;
}

// The fill routine: a solid box (x0, y0)..(x1, y1) inclusive in colour c on screen base (nothing when empty).
void Fill(std::vector<Blit>* out, uint32_t base, uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1, uint32_t c) {
  if (int32_t(x1 - x0) < 0 || int32_t(y1 - y0) < 0) return;
  Blit b;
  b.fill = true;
  b.cmd = 0x00010200;   // PATDSEL | UPDA1
  b.a1_base = base;
  b.a1_flags = 0x4420;
  b.a1_pixel = (y0 << 16) | (x0 & 0xFFFF);
  const uint32_t w = x1 - x0 + 1, h = y1 - y0 + 1;
  b.a1_step = 0x10000 | ((0u - w) & 0xFFFF);
  b.count = (h << 16) | (w & 0xFFFF);
  b.patd = (c << 16) | (c & 0xFFFF);
  out->push_back(b);
}

// Widescreen (vlm_geom): how far a destination window [x, x + w) x [y, y + h) reaches out to the canvas's edges.
// A side that reaches the 4:3 view's edge (scaled as the picture is: fx +$98 = skale) goes on to the canvas's.
struct Grow {
  uint32_t left = 0, right = 0, up = 0, down = 0;
};
Grow Widen(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t skale) {
  Grow g;
  const auto& geo = vlm_geom::G();
  if (!geo.ex && !geo.ey) return g;
  const int32_t sk = int32_t(skale & 3), x0 = int32_t(x), y0 = int32_t(y);
  const int32_t x1 = x0 + int32_t(w), y1 = y0 + int32_t(h);
  // (within 16 view pixels: the enlarged effects' windows stop 2-6 screen pixels short of the view's edge - a thin
  // stripe of border at 4:3, which would sit inside a wider picture)
  const int32_t tol = 16 >> sk;
  if (x0 <= (24 >> sk) + tol) g.left = uint32_t(x0 + geo.ex);
  if (x1 >= (350 >> sk) - tol) g.right = uint32_t(int32_t(kSize) + geo.ex - x1);
  if (y0 <= (69 >> sk) + tol) g.up = uint32_t(y0 + geo.ey);
  if (y1 >= (307 >> sk) - tol) g.down = uint32_t(int32_t(kSize) + geo.ey - y1);
  return g;
}

}  // namespace

std::vector<Blit> Run(const Inputs& in) {
  std::vector<Blit> out;
  auto P = [&](uint32_t off) { return in.fx[off / 4]; };

  // The border colour: two nibbles |((p >> 16) & $1E) - 15| (CRY: cyan, red), intensity 0.
  auto nib = [](uint32_t p) {
    const int32_t v = int32_t((p >> 16) & 0x1E) - 15;
    return uint32_t(v < 0 ? -v : v);
  };
  const uint32_t colour = ((nib(P(0xE0)) << 4) | nib(P(0xE4))) << 8;

  // Where the picture goes: centred, moved by $2C / $30 (from 192). Off screen or a size outside 1..383: the other
  // screen ($F03F54) is cleared (385 x 385) and nothing else.
  uint32_t w = P(0x04) >> 16, h = P(0x08) >> 16;
  uint32_t x = ((kSize - w) >> 1) + ((P(0x2C) >> 16) - 192);
  uint32_t y = (kSize - h) >> 1;
  bool off = false;
  if (int32_t(x) < 0) {
    w += x;
    x = 0;
  } else if (int32_t(x - kSize) >= 0) {
    off = true;
  }
  if (!off) {
    y += (P(0x30) >> 16) - 192;
    if (int32_t(y) < 0) {
      h += y;
      y = 0;
    } else if (int32_t(y - kSize) >= 0) {
      off = true;
    }
  }
  if (!off && (w == 0 || int32_t(w) < 0 || h == 0 || int32_t(h) < 0 || int32_t(w - kSize) >= 0 ||
               int32_t(h - kSize) >= 0))
    off = true;
  const uint32_t ex = uint32_t(vlm_geom::G().ex), ey = uint32_t(vlm_geom::G().ey);
  if (off) {
    Fill(&out, in.screen_f54, 0u - ex, 0u - ey, kSize + ex, kSize + ey, colour);
    return out;
  }
  // The whole destination in the border colour (the module's other three edge fills are never called).
  const uint32_t dest = P(0x00);
  Fill(&out, dest, 0u - ex, 0u - ey, kSize - 1 + ex, kSize - 1 + ey, colour);
  const Grow g = Widen(x, y, P(0x04) >> 16, P(0x08) >> 16, P(0x98) >> 16);
  static const bool debug = std::getenv("VLM_WIDEDEBUG") != nullptr;
  if (debug)
    std::fprintf(stderr, "beta: x %d y %d w %d h %d skale %u straight %u grow %u %u %u %u scale %08X %08X centre %08X %08X\n", int32_t(x), int32_t(y), int(P(0x04) >> 16), int(P(0x08) >> 16), P(0x98) >> 16, P(0x8C) ? 1 : 0, g.left, g.right, g.up, g.down, P(0x0C), P(0x10), P(0x18), P(0x1C));
  const uint32_t a2_pixel = ((y - g.up) << 16) | ((x - g.left) & 0xFFFF);

  // The copy of the last frame, size and the shading re-read (not the clipped size above).
  const uint32_t shade = (P(0x20) - 0x00800000) & 0xFFFFFF;
  w = P(0x04) >> 16, h = P(0x08) >> 16;
  const uint32_t gw = w + g.left + g.right, gh = h + g.up + g.down;   // (widescreen: grown; else w, h)
  Blit b;
  b.iinc = shade;
  b.a1_base = in.screen_f44;
  b.a2_base = dest;
  b.count = (gh << 16) | (gw & 0xFFFF);
  const uint32_t line_step = 0x10000 | ((0u - gw) & 0xFFFF);
  if (P(0x8C)) {
    // Straight: the same place, A1 moved up / down by $1C - 192 rows; phrase mode.
    b.cmd = 0x41802E01;
    b.a1_flags = b.a2_flags = 0x4420;
    b.a1_step = b.a2_step = line_step;
    b.a2_pixel = a2_pixel;
    b.a1_pixel = a2_pixel + ((P(0x1C) - 0x00C00000) & 0xFFFF0000);
    out.push_back(b);
    return out;
  }
  b.cmd = shade ? 0x41802F41 : 0x01800F41;
  b.a1_flags = 0x34420;
  b.a2_flags = 0x14420;
  b.a1_clip = 0x01800180;   // (widescreen: the canvas - vlm_blit)
  b.a2_pixel = a2_pixel;
  b.a2_step = line_step;

  // Sine and cosine of $14 (8.8 into a 256-byte table, interpolated): 16.16, +-0.5.
  const uint32_t table = P(0xA4), angle = P(0x14);
  auto wave = [&](uint32_t i) {
    const uint32_t b0 = in.read_byte(table + (i & 0xFF)), b1 = in.read_byte(table + (i & 0xFF) + 1);
    const int32_t frac = int32_t((angle >> 8) & 0xFF), d = int32_t(int16_t(uint16_t(b1 - b0)));
    return uint32_t(frac * d) + (b0 << 8) - 0x8000;
  };
  const uint32_t i0 = (angle >> 16) & 0xFF;
  const uint32_t sine = wave(i0), cosine = wave(i0 + 0x40);

  // The source rectangle's two sides: (W scale x, H scale y) << 8, turned.
  const uint32_t sw = (w * ((P(0x0C) >> 16) & 0xFFFF)) << 8, sh = (h * ((P(0x10) >> 16) & 0xFFFF)) << 8;
  const uint32_t xx = Mul16(sw, cosine), xy = Mul16(sw, sine);
  const uint32_t yx = 0u - Mul16(sh, sine), yy = Mul16(sh, cosine);
  // Per pixel and per line (the line step undoes the row's whole x side), as integer.fraction register pairs.
  const uint32_t incx = Div(xx, w), incy = Div(xy, w);
  uint32_t stepx = Div(yx, h) - xx, stepy = Div(yy, h) - xy;
  b.a1_inc = (incy & 0xFFFF0000) | (incx >> 16);
  b.a1_finc = (incy << 16) | (incx & 0xFFFF);
  // The start: the centre ($18, $1C, + 0.5) less half of each side.
  auto half = [](uint32_t v) { return uint32_t(int32_t(v) >> 1); };
  uint32_t ox = P(0x18) + 0x8000 - half(xx) - half(yx), oy = P(0x1C) + 0x8000 - half(xy) - half(yy);
  if (gw != w || gh != h) {
    // Widescreen: the same map on a bigger window - each line's true advance (step + w per-pixel steps) kept, the
    // start moved back by the columns / lines added before it, the step taking the longer line.
    const uint32_t downx = stepx + w * incx, downy = stepy + w * incy;
    ox -= g.left * incx + g.up * downx, oy -= g.left * incy + g.up * downy;
    stepx = downx - gw * incx, stepy = downy - gw * incy;
  }
  b.a1_step = (stepy & 0xFFFF0000) | (stepx >> 16);
  b.a1_fstep = (stepy << 16) | (stepx & 0xFFFF);
  b.a1_pixel = (oy & 0xFFFF0000) | (ox >> 16);
  b.a1_fpixel = (oy << 16) | (ox & 0xFFFF);
  out.push_back(b);
  return out;
}

}  // namespace vlm_beta
