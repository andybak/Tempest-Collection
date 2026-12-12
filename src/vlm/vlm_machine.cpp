// The native VLM: VLM's 68K side (see vlm_machine.h).
#include "vlm_machine.h"

#include <algorithm>

#include "vlm_geom.h"

namespace vlm_machine {
namespace {

// The core we know (mwenge's VirtualLightMachine.jag): size and FNV-1a.
constexpr uint32_t kCoreSize = 110508, kCoreHash = 0x03889D41;

// In the core (linked at $192000).
constexpr uint32_t kCore = 0x192000;
constexpr uint32_t kIfxobj = 0x193036;      // the routine: clear, then move.l #imm,d16(a6) / clr.l d16(a6) ...
constexpr uint32_t kSines = 0x196AE8;       // 256 signed bytes (+ one more: a copy of the first)
constexpr uint32_t kSineLookup = 0x197D4A;  // a wave table per oscillator mode
constexpr uint32_t kCubeMask = 0x197E0F;    // 8 bytes: the cube's bits
constexpr uint32_t kOscBank = 0x199B18;     // 128 bytes: a new sub-effect's oscillators
constexpr uint32_t kPixcon = 0x199B98;      // 109 bytes: the interactor block (ends with delay line 1)
constexpr uint32_t kLine1 = 0x199BF8;       // delay line 1: f, p, ring, t, n (word, word, long, word, word)
constexpr uint32_t kBanks = 0x19B0F8;       // av1: 16 bytes, then each bank's offset + $900000
// In RAM above it.
constexpr uint32_t kLine2 = 0x1AE000;
constexpr uint32_t kList = 0x1AE550;        // the effect's six sub-effects (0 = none)
constexpr uint32_t kRefblock = 0x1B4BF8;    // six default sub-effects
constexpr uint32_t kRings = 0x1C03F8;       // the delay lines' rings: 128 entries $300 apart, the lines interleaved
constexpr uint32_t kMatrix = 0x1D83F8;      // the bank: 9 effects x 6 sub-effects x $400
constexpr uint32_t kPSines = 0x1E7540, kPSaw = 0x1E7644, kPSquare = 0x1E7748, kPRamp = 0x1E784C, kPRect = 0x1E7950;
constexpr uint32_t kOscvals = 0x1E8094, kEnvvals = 0x1E80B4, kResults = 0x1E81F4, kGammaBuf = 0x1E8274;
constexpr uint32_t kParticles = 0x1F5278;   // theta's list (count, 512 x 32 bytes)
constexpr uint32_t kCube = 0x1F927C;        // epsilon's second list: the cube of points
constexpr uint32_t kScreen1 = 0x100000, kScreen2 = 0x148000;
constexpr uint32_t kWideBase = 0x400000, kWideScreen = 0x200000;   // widescreen canvases (SetGeometry)
// The GPU's variables (omega's), as the frame finds them.
constexpr uint32_t kTable = 0x198C28, kParamTable = 0x197E20, kGammaModels = 0x1ABB08, kF03F48Value = 0x1A69C0;

constexpr uint32_t kLogo = 0x1AE048 + 3 * 64;  // beastie 3: the Jaguar logo object (x, y, mode +12, data +16)
constexpr uint32_t kLogoBits = 0x199C48;     // its 1-bit picture (320 x 112, in the core)
constexpr uint32_t kFxSize = 0x400, kEffectSize = 6 * kFxSize;

}  // namespace

uint8_t Machine::R8(uint32_t a) {
  a &= 0xFFFFFF;
  if (a < kRamSize) return ram[a];
  if (a >= 0xF03000 && a < 0xF04000) return gpu[a - 0xF03000];
  if (a - kWideBase < wide.size()) return wide[a - kWideBase];
  return 0;
}

void Machine::W8(uint32_t a, uint8_t v) {
  a &= 0xFFFFFF;
  if (a < kRamSize) ram[a] = v;
  else if (a >= 0xF03000 && a < 0xF04000) gpu[a - 0xF03000] = v;
  else if (a - kWideBase < wide.size()) wide[a - kWideBase] = v;
}

void Machine::SetGeometry(int32_t ex, int32_t ey) {
  vlm_geom::Geom& g = vlm_geom::G();
  if (ex == g.ex && ey == g.ey) return;
  const vlm_geom::Geom old = g;
  // Each screen's new address (its logical (0, 0)): the Jaguar's own, or a canvas of its own above the RAM.
  vlm_geom::Geom now;
  now.ex = ex, now.ey = ey, now.row = uint32_t(384 + 2 * ex) * 2;
  const uint32_t size = now.row * uint32_t(384 + 2 * ey);
  if (ex || ey) wide.assign(size_t(2) * kWideScreen, 0);
  const uint32_t old_base[2] = {R32(0xF03F40), R32(0xF03F44)};
  auto at = [&](int i) {
    return (ex || ey) ? kWideBase + uint32_t(i) * kWideScreen + uint32_t(ey) * now.row + uint32_t(ex) * 2
                      : (i ? kScreen2 : kScreen1);
  };
  // The pictures carried over where both have them (the rest black), read before anything is moved.
  std::vector<uint16_t> pic[2];
  const int32_t w = 384 + 2 * ex, h = 384 + 2 * ey;
  for (int i = 0; i < 2; ++i) {
    pic[i].assign(size_t(w) * h, 0);
    for (int32_t y = -ey; y < 384 + ey; ++y)
      for (int32_t x = -ex; x < 384 + ex; ++x)
        if (x >= -old.ex && x < 384 + old.ex && y >= -old.ey && y < 384 + old.ey)
          pic[i][size_t(y + ey) * w + size_t(x + ex)] =
              R16(old_base[i] + uint32_t(y * int32_t(old.row) + x * 2));
  }
  if (!ex && !ey) wide.clear();
  g = now;
  for (int i = 0; i < 2; ++i)
    for (int32_t y = -ey; y < 384 + ey; ++y)
      for (int32_t x = -ex; x < 384 + ex; ++x)
        W16(at(i) + vlm_geom::At(uint32_t(x), uint32_t(y)), pic[i][size_t(y + ey) * w + size_t(x + ex)]);
  // The pointers to them: shown, drawn, being drawn.
  for (uint32_t var : {0xF03F40u, 0xF03F44u, 0xF03F54u}) {
    const uint32_t v = R32(var);
    if (v == old_base[0]) W32(var, at(0));
    else if (v == old_base[1]) W32(var, at(1));
  }
}

bool Machine::Boot(const std::vector<uint8_t>& core, int bank, int effect, std::string* err) {
  uint32_t h = 0x811C9DC5;
  for (uint8_t b : core) h = (h ^ b) * 0x01000193;
  if (core.size() != kCoreSize || h != kCoreHash) {
    *err = "not the VLM core this native VLM knows";
    return false;
  }
  vlm_geom::G() = vlm_geom::Geom{};   // (the Jaguar's screens; SetGeometry after)
  wide.clear();
  std::fill(ram.begin(), ram.end(), 0);
  std::fill(gpu.begin(), gpu.end(), 0);
  std::copy(core.begin(), core.end(), ram.begin() + kCore);

  // ifxobj's stores, from its code.
  ifx_at_.clear(), ifx_value_.clear();
  for (uint32_t pc = kIfxobj + 14;;) {   // past: movea.l a6,a1 / move.l #255,d0 / clr.l (a1)+ / dbf d0
    const uint16_t op = R16(pc);
    if (op == 0x2D7C) {   // move.l #imm,d16(a6)
      ifx_value_.push_back(R32(pc + 2)), ifx_at_.push_back(R16(pc + 6));
      pc += 8;
    } else if (op == 0x42AE) {   // clr.l d16(a6)
      ifx_value_.push_back(0), ifx_at_.push_back(R16(pc + 2));
      pc += 4;
    } else {
      break;
    }
  }
  if (ifx_at_.size() < 40) {
    *err = "the default sub-effect values were not found";
    return false;
  }

  // The screens (cleared to $7700), the wave tables.
  for (uint32_t s : {kScreen1, kScreen2})
    for (uint32_t i = 0; i < 384 * 384; ++i) W16(s + 2 * i, 0x7700);
  ram[kSines + 256] = ram[kSines];
  for (uint32_t i = 0; i <= 256; ++i) {
    const int s = int8_t(ram[kSines + i]);
    ram[kPRect + i] = uint8_t(2 * (s < 0 ? -s : s));
    ram[kPSines + i] = uint8_t(s + 0x80);
  }
  for (uint32_t i = 0; i < 256; ++i) {
    const int v = 2 * int(i);
    ram[kPRamp + i] = uint8_t(i);
    ram[kPSaw + i] = uint8_t(v < 0xFF ? 0xFF - v : v - 0xFF);
    ram[kPSquare + i] = i < 128 ? 0xFF : 0;
  }
  ram[kPSquare - 4] = ram[kPSaw];
  ram[kPSquare + 256] = ram[kPSquare];

  // The six default sub-effects, the delay lines, the bank and the effect.
  for (uint32_t k = 0; k < 6; ++k) NewFxobj(kRefblock + k * kFxSize);
  ResetDelays();
  // The logo object (shown only while delta's mode 3 places it; vlm_picture).
  W32(kLogo + 16, kLogoBits);
  Select(bank, effect);

  // Theta's particles: none. The cube: an 8 x 8 x 8 lattice, a point where the mask has a bit (the rest dead).
  W32(kParticles, 0xFFFFFFFF);
  for (uint32_t i = 0; i < 512 * 32; ++i) ram[kParticles + 4 + i] = 0;
  {
    uint32_t p = kCube + 4, count = 0xFFFFFFFF;
    uint16_t carry = 0;   // each long's low word: the coordinate before (the 68K swaps one register)
    for (int z = 7; z >= 0; --z)
      for (int y = 7; y >= 0; --y) {
        const uint8_t bits = ram[kCubeMask + (7 - y)];
        for (int x = 7; x >= 0; --x, p += 32) {
          if (!(bits >> x & 1)) {
            W16(p + 14, 0);
            continue;
          }
          const int c[3] = {x, y, z};
          for (int k = 0; k < 3; ++k) {
            const uint16_t v = uint16_t(c[k] * 4 - 16);
            W32(p + 4 * k, uint32_t(v) << 16 | carry);
            carry = v;
          }
          W16(p + 12, uint16_t((z << 5 | y << 1) << 8));
          W16(p + 14, uint16_t((x << 12) + 0x8000));
          for (uint32_t i = 16; i < 32; ++i) ram[p + i] = 0;
          ++count;
        }
      }
    W32(kCube, count);
  }
  for (uint32_t i = 0; i < 32; ++i) ram[kEnvvals + i] = 0;

  // The GPU's variables.
  W32(0xF03F3C, 0);   // trig
  W32(0xF03F40, kScreen1), W32(0xF03F44, kScreen2), W32(0xF03F48, kF03F48Value), W32(0xF03F54, kScreen1);
  const uint32_t in_buf[8] = {kTable, kOscvals, kList, kResults, kParamTable, kLine1, kGammaModels, kGammaBuf};
  for (uint32_t i = 0; i < 8; ++i) W32(0xF03F60 + 4 * i, in_buf[i]);
  return true;
}

void Machine::NewFxobj(uint32_t at) {
  for (uint32_t i = 0; i < kFxSize; ++i) ram[at + i] = 0;
  for (size_t i = 0; i < ifx_at_.size(); ++i) W32(at + ifx_at_[i], ifx_value_[i]);
  for (uint32_t i = 0; i < 64; ++i) {
    W32(at + 0x100 + 4 * i, 0xFFFF);
    W16(kResults + 2 * i, 0);
    W32(at + 0x200 + 4 * i, 0);
  }
  for (uint32_t i = 0; i < 128; ++i) ram[at + 0x300 + i] = ram[kOscBank + i];
  for (uint32_t i = 0; i < 109; ++i) ram[at + 0x380 + i] = ram[kPixcon + i];
}

void Machine::ResetDelays() {
  W16(kLine1, 2), W16(kLine1 + 2, 0), W32(kLine1 + 4, kRings), W16(kLine1 + 8, 2), W16(kLine1 + 10, 15);
  W16(kLine2, 3), W16(kLine2 + 2, 0), W32(kLine2 + 4, kRings + 0x300), W16(kLine2 + 8, 2), W16(kLine2 + 10, 15);
  for (uint32_t i = 0; i < 128; ++i) W32(kRings + i * 0x300 + 248, 0);
}

void Machine::Unpack(int bank) {
  for (uint32_t i = 0; i < 9 * kEffectSize; ++i) ram[kMatrix + i] = 0xFF;
  uint32_t src = kBanks + (R32(kBanks + 16 + 4 * uint32_t(bank)) - 0x900000);
  // Each effect: the one before (the first: the defaults), then (skip, byte) pairs - skip on, write, step one -
  // until a skip would reach the end; that pair starts the next effect.
  for (uint32_t e = 0; e < 9; ++e) {
    const uint32_t to = kMatrix + e * kEffectSize, from = e ? to - kEffectSize : kRefblock;
    std::copy(ram.begin() + from, ram.begin() + from + kEffectSize, ram.begin() + to);
    if (e) src -= 2;
    for (uint32_t n = 0;;) {
      const uint8_t skip = ram[src], value = ram[src + 1];
      src += 2;
      if (n >= kEffectSize) break;
      n += skip;
      if (n >= kEffectSize) break;
      ram[to + n] = value;
      ++n;
    }
  }
}

void Machine::Load(int effect) {
  uint32_t fx = kMatrix + uint32_t(effect - 1) * kEffectSize;
  for (uint32_t k = 0; k < 6; ++k, fx += kFxSize) {
    W32(kList + 4 * k, 0);
    if (!R32(fx + 0xF8)) continue;
    W32(kList + 4 * k, fx);
    for (uint32_t o = 0; o < 8; ++o) {   // each oscillator's wave table by its mode (mode 6 keeps its own)
      const uint32_t osc = fx + 0x300 + 16 * o;
      const int16_t mode4 = int16_t(R16(osc + 14) << 2);
      if (mode4 != 24) W32(osc + 8, R32(kSineLookup + int32_t(mode4)));
    }
  }
  // The interactor block from the first sub-effect's copy (the delay lines' own ring and position kept), then
  // the delay lines reset.
  const uint16_t p1 = R16(kLine1 + 2), p2 = R16(kLine2 + 2);
  const uint32_t r1 = R32(kLine1 + 4), r2 = R32(kLine2 + 4);
  const uint32_t first = R32(kList) + 0x380;
  for (uint32_t i = 0; i < 109; ++i) W8(kPixcon + i, R8(first + i));
  W16(kLine1 + 2, p1), W32(kLine1 + 4, r1), W16(kLine2 + 2, p2), W32(kLine2 + 4, r2);
  ResetDelays();
  W16(kLogo + 12, 0xFFFF);   // the logo off (delta's mode 3 puts it back)
}

void Machine::Select(int bank, int effect) {
  Unpack(bank);
  Load(effect);
}

void Machine::Swap() {
  const uint32_t d = R32(0xF03F40), c = R32(0xF03F44);
  W32(0xF03F40, c), W32(0xF03F44, d), W32(0xF03F54, c);
}

}  // namespace vlm_machine
