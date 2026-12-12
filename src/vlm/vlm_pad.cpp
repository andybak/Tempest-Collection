// The native VLM: the pad's envelopes and the interactor (see vlm_pad.h).
#include "vlm_pad.h"

namespace vlm_pad {
namespace {

constexpr uint32_t kPixcon = 0x199B98, kPiycon = kPixcon + 28;   // the two inertial controls
constexpr uint32_t kAdsrA = kPiycon + 28, kAdsrB = kAdsrA + 10, kAdsrC = kAdsrB + 10;
constexpr uint32_t kPy = 0x199BF0, kPx = 0x199BF4;
constexpr uint32_t kEnvvals = 0x1E80B4;

bool Negative(uint32_t a, uint32_t b) { return int32_t(a - b) < 0; }   // the 68K's N after cmp.l b,a

// One envelope: e = its state block (attack, decay, sustain, release words; state word at +8), v = its level.
void Envelope(vlm_params::Bus& m, uint32_t e, uint32_t v, bool down) {
  const uint32_t level = m.R16(v);
  switch (m.R16(e + 8)) {
    case 0:   // waiting for a press
      if (down) m.W16(e + 8, 1);
      break;
    case 1: {   // attack
      if (!down) { m.W16(e + 8, 4); break; }
      uint32_t n = level + (m.R16(e) >> 2);
      if (int32_t(n) > 0xFFFF) n = 0xFFFF, m.W16(e + 8, 2);
      m.W16(v, uint16_t(n));
      break;
    }
    case 2: {   // decay to the sustain level
      if (!down) { m.W16(e + 8, 4); break; }
      uint32_t n = level - (m.R16(e + 2) >> 2);
      const uint32_t sustain = m.R16(e + 4);
      if (Negative(n, sustain)) n = sustain, m.W16(e + 8, 3);
      m.W16(v, uint16_t(n));
      break;
    }
    case 3:   // sustain while held
      if (!down) m.W16(e + 8, 4);
      break;
    case 4: {   // release (a press attacks again)
      if (down) { m.W16(e + 8, 1); break; }
      const uint32_t n = level - (m.R16(e + 6) >> 2);
      if (int32_t(n) >= 0) {
        m.W16(v, uint16_t(n));
      } else {
        m.W16(v, 0);
        m.W16(e + 8, 0);
      }
      break;
    }
    default:
      break;
  }
}

// One inertial control: c = position, speed (+4), acceleration (+8), friction (+12), high limit (+16), low (+20),
// top speed (+24). dir: -1 down / up pressed (toward low), +1 toward high, 0 let go.
void Inertia(vlm_params::Bus& m, uint32_t c, int dir) {
  uint32_t pos = m.R32(c), vel = m.R32(c + 4);
  const uint32_t acc = m.R32(c + 8), friction = m.R32(c + 12), high = m.R32(c + 16), low = m.R32(c + 20),
                 top = m.R32(c + 24);
  const bool limited = high != low;
  auto stop = [&](uint32_t at) {
    m.W32(c, at);
    m.W32(c + 4, 0);
  };
  if (dir == 0) {
    const bool neg = int32_t(vel) < 0;
    const uint32_t mag = neg ? 0u - vel : vel;
    if (Negative(mag, friction)) { m.W32(c + 4, 0); return; }   // slower than the friction: stopped
    vel -= neg ? 0u - friction : friction;
  } else if (dir < 0) {
    if (limited && Negative(pos, low)) return stop(low);
    if (!Negative(vel, 0u - top)) vel -= acc;
  } else {
    if (limited && !Negative(pos, high)) return stop(high);
    if (Negative(vel, top)) vel += acc;
  }
  m.W32(c + 4, vel);
  pos += vel;
  m.W32(c, pos);
  if (!limited) return;
  if (Negative(pos, low)) return stop(low);
  if (!Negative(pos, high)) return stop(high);
}

}  // namespace

void Blank(vlm_params::Bus& m, uint32_t pad) {
  const bool vlm_mode = m.R16(kVlmMode) != 0;
  const uint32_t p = vlm_mode ? pad : 0;
  Envelope(m, kAdsrC, kEnvvals + 10, p & kC);
  Envelope(m, kAdsrB, kEnvvals + 12, p & kB);
  Envelope(m, kAdsrA, kEnvvals + 14, p & kA);
  if (!vlm_mode) return;
  // Left / up = toward low (both of a pair: low), right / down = toward high.
  Inertia(m, kPixcon, (pad & kLeft) ? -1 : (pad & kRight) ? 1 : 0);
  Inertia(m, kPiycon, (pad & kUp) ? -1 : (pad & kDown) ? 1 : 0);
  m.W32(kPx, (m.R32(kPixcon) >> 8) & 0xFFFF);
  m.W32(kPy, (m.R32(kPiycon) >> 8) & 0xFFFF);
}

}  // namespace vlm_pad
