// The native VLM: how a sub-effect's parameters move each frame - the update VLM's GPU main loop (omega) runs on
// each fxobj after its module has drawn: the eight oscillators step, each gives a value (a wave table, a ramp, or the
// audio), and each of the 64 parameters with a modulation word becomes its base value plus the oscillators it
// selects, scaled by its entry in the parameter table. Our code from what omega computes; checked against the
// emulated one (vlm_blitcheck, VLM_BLITCHECK: "paramcheck").
#pragma once

#include <cstdint>

namespace vlm_params {

// Memory as the GPU sees it (big-endian bytes; main RAM and the GPU's own RAM).
struct Bus {
  virtual ~Bus() = default;
  virtual uint8_t R8(uint32_t a) = 0;
  virtual void W8(uint32_t a, uint8_t v) = 0;
  uint16_t R16(uint32_t a) { return uint16_t(R8(a) << 8 | R8(a + 1)); }
  uint32_t R32(uint32_t a) { return uint32_t(R16(a)) << 16 | R16(a + 2); }
  void W16(uint32_t a, uint16_t v) { W8(a, uint8_t(v >> 8)), W8(a + 1, uint8_t(v)); }
  void W32(uint32_t a, uint32_t v) { W16(a, uint16_t(v >> 16)), W16(a + 2, uint16_t(v)); }
};

// The addresses omega takes from its in_buf ($F03F60...).
struct Where {
  uint32_t fx = 0;        // the fxobj ([$F03FDC])
  uint32_t oscvals = 0;   // the oscillator values, 8 words, + 8 more read at +32 ([$F03F64])
  uint32_t results = 0;   // one word per parameter, the modulation before scaling ([$F03F6C])
  uint32_t pbinfo = 0;    // the parameter table, 40 bytes per parameter ([$F03F70])
  uint32_t delayf = 0;    // the audio values ([$F03F74])
};

// One fxobj's update, reading and writing through the bus.
void Update(Bus& m, const Where& w);

}  // namespace vlm_params
