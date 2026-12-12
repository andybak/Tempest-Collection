// theta: see vlm_theta.h. Arithmetic as the GPU's: 32-bit wrap-around, comparisons on the sign of the difference.
#include "vlm_theta.h"

namespace vlm_theta {
namespace {

constexpr uint32_t kInBuf = 0xF03F60;
constexpr uint32_t kSlot = 32, kSlots = 512, kMax = 500;

int32_t S(uint32_t v) { return int32_t(v); }
uint32_t Sar(uint32_t v, int n) { return uint32_t(int32_t(v) >> n); }
uint32_t Abs(uint32_t v) { return (v & 0x80000000u) ? 0u - v : v; }
uint32_t Tri(uint32_t v) { return Abs((v & 0x1FFFFF) - 0xFFFFF); }

}  // namespace

void Run(vlm_params::Bus& m, uint32_t fx) {
  auto F = [&](uint32_t o) { return m.R32(fx + o); };
  const uint32_t list = m.R32(m.R32(m.R32(kInBuf) + 12));
  const uint32_t slots = list + 4;
  uint32_t count = m.R32(list);
  // The new particle.
  const uint32_t x = F(0x24) - 0xC00000, y = F(0x28) - 0xC00000, z = F(0x34);
  const uint32_t vx = Sar(F(0x38), 4) + (F(0xB8) << 1), vy = Sar(F(0x40), 4) + (F(0xBC) << 1),
                 vz = Sar(F(0x94), 4) + Sar(F(0xCC), 1);
  const uint32_t ax = F(0x5C) - 0x8000, ay = F(0x60) - 0x8000, az = F(0x64) - 0x8000;
  const uint32_t life = F(0x54) | 1;
  const uint32_t colour = (((Tri(F(0xE0)) >> 16) << 4) | (Tri(F(0xE4)) >> 16)) << 8;
  const uint32_t wear = F(0x58) >> 4;
  const uint32_t timer = F(0x04) - 1;
  m.W32(fx + 0x04, timer);
  if (S(timer) < 0) {
    m.W32(fx + 0x04, F(0x80) >> 16);
    if (S(kMax - count) >= 0) {
      m.W32(list, ++count);
      uint32_t p = slots;
      while (m.R16(p + 14)) p += kSlot;   // the first free slot
      m.W32(p, x), m.W32(p + 4, y), m.W32(p + 8, z);
      m.W16(p + 12, uint16_t(colour)), m.W16(p + 14, uint16_t(life));
      m.W32(p + 16, vx), m.W32(p + 20, vy), m.W32(p + 24, vz);
    }
  }
  // Every live one moves; the scan stops after count + 1 live ones or the last slot.
  uint32_t left = count, died = 0;
  const uint32_t acc[3] = {ax, ay, az};
  for (uint32_t i = 0, p = slots; i < kSlots; ++i, p += kSlot) {
    uint32_t l = m.R16(p + 14);
    if (l) {
      for (uint32_t k = 0; k < 3; ++k) {
        const uint32_t v = m.R32(p + 16 + 4 * k);
        m.W32(p + 4 * k, m.R32(p + 4 * k) + v);
        m.W32(p + 16 + 4 * k, v + acc[k]);
      }
      l -= wear;
      if (S(l - 1) < 0) l = 0, ++died;
      m.W16(p + 14, uint16_t(l));
      --left;
    }
    if (i + 1 < kSlots && S(left) < 0) break;
  }
  m.W32(list, m.R32(list) - died);
}

}  // namespace vlm_theta
