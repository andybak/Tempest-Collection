// One frame of omega: see vlm_frame.h.
#include "vlm_frame.h"

#include "vlm_alpha.h"
#include "vlm_audio.h"
#include "vlm_beta.h"
#include "vlm_blit.h"
#include "vlm_delta.h"
#include "vlm_epsilon.h"
#include "vlm_gamma.h"
#include "vlm_sigma.h"
#include "vlm_theta.h"

namespace vlm_frame {
namespace {

constexpr uint32_t kRing = 0x600, kRecord = 0x300;   // an echo ring entry; what is recorded of the fxobj

// A sub-effect's module on the fxobj at fx (+$FC: module index << 16 | mode).
bool RunModule(vlm_params::Bus& m, uint32_t fx, std::string* why) {
  const uint32_t which = m.R32(fx + 0xFC);
  m.W32(kMode, which & 0xFFFF);
  switch (which >> 16) {
    case 0: {   // alpha
      vlm_alpha::Globals g;
      g.screen = m.R32(kDscreen), g.mode = which & 0xFFFF, g.update = m.R32(kEchoing) & 1;
      if (vlm_alpha::Run(m, fx, g)) return true;
      if (why) *why = "alpha mode " + std::to_string(which & 0xFFFF);
      return false;
    }
    case 1: {   // beta
      vlm_beta::Inputs in;
      for (uint32_t i = 0; i < 64; ++i) in.fx[i] = m.R32(fx + 4 * i);
      in.screen_f44 = m.R32(kCscreen), in.screen_f54 = m.R32(kDrawScreen);
      in.read_byte = [&m](uint32_t a) { return m.R8(a); };
      m.W16(m.R32(m.R32(kInBuf) + 4), uint16_t(in.fx[0x98 / 4] >> 16));   // the scale, for the 68K
      for (const vlm_beta::Blit& b : vlm_beta::Run(in)) vlm_blit::Execute(m, b);
      return true;
    }
    case 2:   // gamma
      if (vlm_gamma::Run(m, fx)) return true;
      if (why) *why = "gamma model with no faces";
      return false;
    case 4:   // delta
      if (vlm_delta::Run(m, fx, m.R32(kDscreen), which & 0xFFFF)) return true;
      if (why) *why = "delta mode " + std::to_string(which & 0xFFFF);
      return false;
    case 5:   // epsilon
      if (vlm_epsilon::Run(m, fx, m.R32(kEchoing) & 1)) return true;
      if (why) *why = "epsilon kind " + std::to_string(m.R32(fx + 0xE8)) + " or endless list";
      return false;
    case 6:   // theta
      vlm_theta::Run(m, fx);
      return true;
    case 9:   // sigma
      if (vlm_sigma::Run(m, fx)) return true;
      if (why) *why = "sigma kind " + std::to_string(m.R32(fx + 0xE8));
      return false;
    default:
      if (why) *why = "module " + std::to_string(which >> 16);
      return false;
  }
}

// dbeast: a delay line (f, p, ring, t, n at its address) whose f is this sub-effect records the fxobj into its ring
// at p and hands back the echo runs: n entries from p - t n, t apart.
struct Echo { bool on = false; uint32_t line = 0, index = 0, step = 0, count = 0, ring = 0; };
Echo DelayLine(vlm_params::Bus& m, uint32_t fx, uint32_t k) {
  const uint32_t lines[2] = {m.R32(kInBuf + 0x14), m.R32(m.R32(kInBuf) + 32)};
  for (uint32_t line : lines) {
    const uint32_t f = int16_t(m.R16(line));
    if (int32_t(f) < 0) return {};   // a line switched off ends the search
    if (f != k) continue;
    Echo e;
    e.on = true, e.line = line;
    const uint32_t p = m.R16(line + 2) & 0x3F;
    e.ring = m.R32(line + 4);
    for (uint32_t i = 0; i < kRecord; ++i) m.W8(e.ring + p * kRing + i, m.R8(fx + i));
    e.step = m.R16(line + 8), e.count = m.R16(line + 10);
    e.index = p - e.step * e.count;
    m.W32(kEchoing, 1);
    return e;
  }
  return {};
}

}  // namespace

bool Frame(vlm_params::Bus& m, const uint32_t fft[64][4], std::string* why) {
  const uint32_t table = m.R32(kInBuf), list = m.R32(kInBuf + 8);
  vlm_params::Where w;
  w.oscvals = m.R32(kInBuf + 4), w.results = m.R32(kInBuf + 0xC), w.pbinfo = m.R32(kInBuf + 0x10);
  w.delayf = m.R32(kInBuf + 0x14);
  for (uint32_t k = 0; k < 6; ++k) {
    const uint32_t fx = m.R32(list + 4 * k);
    if (!fx) continue;
    const Echo e = DelayLine(m, fx, k);
    if (e.on) {
      uint32_t index = e.index;
      for (uint32_t n = e.count; n; --n, index += e.step) {   // (a count of 0 runs 2^32 times on the GPU)
        const uint32_t entry = e.ring + (index & 0x3F) * kRing;
        if (!m.R32(entry + 0xF8)) continue;   // never recorded
        m.W32(entry, m.R32(kDscreen));
        if (!RunModule(m, entry, why)) return false;
      }
      m.W16(e.line + 2, uint16_t(m.R16(e.line + 2) + 1));
    }
    m.W32(fx, m.R32(kDrawScreen));
    m.W32(fx + 0xF0, m.R32(kTrig));
    m.W32(kEchoing, 0);
    if (!RunModule(m, fx, why)) return false;
    w.fx = fx;
    vlm_params::Update(m, w);
  }
  vlm_audio::Analyse(m, table, fft);
  return true;
}

}  // namespace vlm_frame
