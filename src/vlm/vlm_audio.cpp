// psi's music analysis: see vlm_audio.h. Comparisons are the GPU's signed ones (on the 32-bit difference).
#include "vlm_audio.h"

namespace vlm_audio {

void Analyse(vlm_params::Bus& m, uint32_t table, const uint32_t window[64][4]) {
  const uint32_t cobuf = m.R32(table + 28);
  m.W32(0xF03FF8, m.R32(table + 44) + 4);   // (a pointer psi keeps for its later work)

  // 64 bins: each the mean of 4 FFT longs from its own (overlapping windows), held at the peak and falling $3000 a
  // frame. A flag per bin (at cobuf + $FC + 4 i): the bin after it is a peak (over this one and the next, both
  // before this frame's update - past the end, the flags just written).
  for (uint32_t i = 0; i < 64; ++i) {
    uint32_t sum = 0;
    for (uint32_t k = 0; k < 4; ++k) sum += window[i][k];
    const uint32_t mean = sum >> 2;
    const uint32_t a = cobuf + 4 * i;
    const uint32_t cur = m.R32(a), next = m.R32(a + 4), after = m.R32(a + 8);
    const bool peak = int32_t(cur - next) < 0 && int32_t(after - next) < 0;
    m.W32(cobuf + 0xFC + 4 * i, peak ? 1 : 0);
    uint32_t held = cur - 0x3000;
    if (int32_t(held) < 0) held = 0;
    if (int32_t(held - mean) < 0) held = mean;
    m.W32(a, held);
  }

  // 5 bands: avbank entries of 8 bytes (first bin, last bin, threshold, floor).
  const uint32_t bank = m.R32(table + 36), levels = m.R32(table + 40);
  const uint32_t old = m.R32(kTrig);
  uint32_t fired = 0;
  for (uint32_t b = 0; b < 5; ++b) {
    const uint32_t e = bank + 8 * b;
    uint32_t first = m.R16(e), n = m.R16(e + 2) - first;
    if (int32_t(n) < 0) n = 0u - n, first = m.R16(e + 2);
    uint32_t peak = 0;
    for (uint32_t i = 0; i <= n; ++i) {
      const uint32_t v = m.R32(cobuf + 4 * (first + i));
      if (int32_t(v - peak) >= 0) peak = v;
    }
    peak <<= 1;
    if (int32_t(peak) < 0) peak = 0;
    else if (peak > 0xFFFF) peak = 0xFFFF;
    // The level: falls $200 a frame, never under the band's peak.
    uint32_t level = m.R16(levels + 2 * b) - 0x200;
    if (int32_t(level - peak) < 0) level = peak;
    m.W16(levels + 2 * b, uint16_t(level));
    // The threshold follows a higher peak (and fires), else sinks $300 a frame; no firing at or under the floor.
    uint32_t threshold = m.R16(e + 4);
    const uint32_t floor = m.R16(e + 6);
    bool fire = false;
    if (int32_t(threshold - peak) < 0) {
      fire = true;
      threshold = peak;
    } else {
      threshold -= 0x300;
      if (int32_t(threshold) < 0) threshold = 0;
    }
    if (int32_t(floor - peak) >= 0) fire = false;
    m.W16(e + 4, uint16_t(threshold));
    if (fire) fired |= 1u << b;
  }
  m.W32(kTrig, ((old & 0xFFFFFF00u) ^ (fired << 8)) | fired);
}

}  // namespace vlm_audio
