// omega's parameter update: see vlm_params.h. GPU arithmetic: 32-bit wrapping, IMULT = signed 16 x 16 of the low
// words, MULT unsigned, SHARQ arithmetic.
#include "vlm_params.h"

namespace vlm_params {
namespace {

int32_t S16(uint32_t v) { return int16_t(uint16_t(v)); }

uint32_t Abs(uint32_t v) { return (v & 0x80000000u) ? 0u - v : v; }

// Signed 16.16 product (|a| |b| >> 16 mod 2^32, negated when exactly one is negative), as beta's.
uint32_t Mul16(uint32_t a, uint32_t b) {
  const bool neg = ((a >> 31) ^ (b >> 31)) & 1;
  const uint32_t p = uint32_t((uint64_t(Abs(a)) * Abs(b)) >> 16);
  return neg ? 0u - p : p;
}

}  // namespace

void Update(Bus& m, const Where& w) {
  const uint32_t bank = w.fx + 0x300;   // 8 oscillators x 16 bytes: phase, step, wave table, mode

  // The oscillators step (mode 6: held).
  for (uint32_t k = 0; k < 8; ++k) {
    const uint32_t e = bank + 16 * k;
    const uint32_t step = m.R32(e + 12) == 6 ? 0 : m.R32(e + 4);
    m.W32(e, m.R32(e) + step);
  }

  // Their values (words): mode >= 7 = the audio (a long from the delayf table, mode 7 at -8), 3 = a ramp (phase >> 8),
  // else the wave table at the phase (8.8, interpolated).
  for (uint32_t k = 0; k < 8; ++k) {
    const uint32_t e = bank + 16 * k;
    const uint32_t phase = m.R32(e), table = m.R32(e + 8), mode = m.R32(e + 12);
    uint32_t v;
    if (int32_t(mode - 7) >= 0) {
      v = m.R32(w.delayf - 8 + ((mode - 7) << 2));
    } else if (mode == 3) {
      v = phase >> 8;
    } else {
      const uint32_t t = table + ((phase >> 16) & 0xFF);
      const uint32_t b0 = m.R8(t), b1 = m.R8(t + 1);
      v = (b0 << 8) + uint32_t(S16((phase >> 8) & 0xFF) * S16(b1 - b0));
    }
    m.W16(w.oscvals + 2 * k, uint16_t(v));
  }

  // The parameters. Modulation word 0: bits 0-7 pick oscillators, bits 8-15 pick which of the 8 words at
  // oscvals + 32 is the depth; word 1 >> 1 = the amount.
  for (uint32_t p = 0; p < 64; ++p) {
    const uint32_t sel = m.R16(w.fx + 0x100 + 4 * p);
    if (!sel) continue;
    const uint32_t amount = (m.R16(w.fx + 0x102 + 4 * p) >> 1) & 0x7FFF;
    // The picked oscillators (centred on $8000). The running product is not reset between them: from the second
    // on, each is scaled by the one before (as omega does).
    uint32_t r5 = 0x7FFF, sum = 0, depth = 0xFFFE, bits = sel;
    for (uint32_t k = 0; k < 8; ++k) {
      if (bits & 1) {
        r5 = uint32_t((S16(m.R16(w.oscvals + 2 * k) - 0x8000) * S16(r5)) >> 16);
        sum += r5;
      }
      if (bits & 0x100) depth = m.R16(w.oscvals + 32 + 2 * k);
      bits >>= 1;
    }
    const uint32_t scale = ((depth & 0xFFFF) * (amount & 0xFFFF)) >> 16;
    const uint32_t mod = uint32_t((S16(scale) * S16(sum)) >> 15) + 0x8000;
    m.W16(w.results + 2 * p, uint16_t(mod));

    // Into the parameter the table names, scaled by its range: type 2 signed 16.16 (centred), else unsigned 16 x 16
    // (centred when bit 7 is set); on the base value at +$200.
    const uint32_t e = w.pbinfo + 40 * p + 30;
    const uint32_t type = m.R8(e + 3), index = m.R16(e + 4), range = m.R32(e + 6);
    uint32_t v;
    if ((type & 0x7F) == 2) {
      v = Mul16(range, mod) - (range >> 1);
    } else {
      v = ((mod & 0xFFFF) * (range & 0xFFFF)) >> 16;
      if (type & 0x80) v -= range >> 1;
    }
    v += m.R32(w.fx + 0x200 + 4 * p);
    m.W32(w.fx + (index << 2), v);
  }
}

}  // namespace vlm_params
