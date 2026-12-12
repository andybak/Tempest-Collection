// vlm_cart.cpp - see vlm_cart.h.
#include "vlm_cart.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace vlm_cart {
namespace {

constexpr uint32_t kCartBase = 0x800000;
constexpr uint32_t kCoreBase = 0x192000;
constexpr uint32_t kAudioEntry = 0x19203E;   // vlm.s "audio": movea.l #stack,sp (2E7C ...)
constexpr uint32_t kStubAt = 0x2000;         // the boot address $802000
constexpr uint32_t kCoreAt = 0x2100;         // the core's copy in our cartridge

uint32_t Be32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }

void Put16(std::vector<uint8_t>& v, uint16_t x) {
  v.push_back(uint8_t(x >> 8));
  v.push_back(uint8_t(x));
}
void Put32(std::vector<uint8_t>& v, uint32_t x) {
  Put16(v, uint16_t(x >> 16));
  Put16(v, uint16_t(x));
}

}  // namespace

std::vector<uint8_t> Build(const std::vector<uint8_t>& jag, Info* info, std::string* err) {
  if (jag.size() < kStubAt + 0x100 || Be32(&jag[0x404]) != kCartBase + kStubAt) {
    *err = "not a Jaguar cartridge booting at $802000";
    return {};
  }
  // cdboot1.s: lea vlm,a0 (41F9 src) / lea $192000,a1 (43F9 00192000) / lea vlmx,a2 (45F9 end)
  static const uint8_t kPattern[] = {0x43, 0xF9, 0x00, 0x19, 0x20, 0x00, 0x45, 0xF9};
  auto it = std::search(jag.begin(), jag.end(), std::begin(kPattern), std::end(kPattern));
  if (it == jag.end() || it - jag.begin() < 6 || jag.end() - it < 12) {
    *err = "the VLM core's copy loop was not found (is this VirtualLightMachine.jag?)";
    return {};
  }
  const size_t at = size_t(it - jag.begin());
  if (jag[at - 6] != 0x41 || jag[at - 5] != 0xF9) {
    *err = "unexpected code before the VLM copy loop";
    return {};
  }
  const uint32_t src = Be32(&jag[at - 4]), end = Be32(&jag[at + 8]);
  if (src < kCartBase || end <= src || end - kCartBase > jag.size() || ((end - src) & 3)) {
    *err = "the VLM core's bounds are wrong";
    return {};
  }
  const uint32_t size = end - src;
  const uint8_t* core = &jag[src - kCartBase];
  const uint32_t entry_off = kAudioEntry - kCoreBase;
  if (entry_off + 2 > size || core[entry_off] != 0x2E || core[entry_off + 1] != 0x7C) {
    *err = "the VLM core's audio entry is not where expected";
    return {};
  }

  // The DSP's I2S handler (ians.s data_array, copied to $F1B97C) checks a "data track" flag that its subcode reader
  // takes from the CD (BUTCH $DFFF1A, alternate-bank r13 bit 30, set at start): while it is set the samples are
  // read and thrown away (the analysis sees silence). With no CD it never clears, so the branch around the discard,
  // $F1BC5A "jr eq" (D4A2), becomes "jr always" (D4A0): every sample reaches the analysis.
  std::vector<uint8_t> core_copy(core, core + size);
  if (info) info->core = core_copy;
  {
    static const uint8_t kDspStart[] = {0x98, 0x1E, 0xBA, 0x34, 0x00, 0xF1, 0xD3, 0xC0};   // movei #$F1BA34,r30; jump
    auto d = std::search(core_copy.begin(), core_copy.end(), std::begin(kDspStart), std::end(kDspStart));
    const size_t at_jr = d == core_copy.end() ? 0 : size_t(d - core_copy.begin()) + (0xF1BC5A - 0xF1B97C);
    if (!at_jr || at_jr + 2 > core_copy.size() || core_copy[at_jr] != 0xD4 || core_copy[at_jr + 1] != 0xA2) {
      *err = "the VLM DSP's line-in check is not where expected";
      return {};
    }
    core_copy[at_jr + 1] = 0xA0;
  }
  core = core_copy.data();

  std::vector<uint8_t> cart(jag.begin(), jag.begin() + kStubAt);
  // The stub (68000):
  //   lea     $802100,a0
  //   lea     $192000,a1
  //   move.w  #longs-1,d0
  // .copy: move.l (a0)+,(a1)+
  //   dbf     d0,.copy
  //   jmp     $19203E
  Put16(cart, 0x41F9); Put32(cart, kCartBase + kCoreAt);
  Put16(cart, 0x43F9); Put32(cart, kCoreBase);
  Put16(cart, 0x303C); Put16(cart, uint16_t(size / 4 - 1));
  Put16(cart, 0x22D8);
  Put16(cart, 0x51C8); Put16(cart, 0xFFFC);
  // tests: VLM_ENTRY=<hex address> starts elsewhere (192000 = "free", the free-running demo)
  const char* entry = std::getenv("VLM_ENTRY");
  Put16(cart, 0x4EF9); Put32(cart, entry ? uint32_t(std::strtoul(entry, nullptr, 16)) : kAudioEntry);
  cart.resize(kCoreAt, 0);
  cart.insert(cart.end(), core, core + size);
  // A cartridge size the core is used to (a power of two, 256 KB at least), padded with $FF like an empty ROM.
  size_t want = 0x40000;
  while (want < cart.size()) want <<= 1;
  cart.resize(want, 0xFF);
  if (info) {
    info->core_size = size;
    info->audio_entry = kAudioEntry;
  }
  return cart;
}

}  // namespace vlm_cart
