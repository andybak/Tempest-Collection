// The native VLM: what VLM's 68K does for the GPU. At start it builds the wave tables from the sine table, six
// default sub-effect objects (their values replayed from the program's own ifxobj at run time), the theta particle
// list (empty) and the cube of points; when an effect is chosen it unpacks the bank (gm: the bank's 9 effects, each
// a list of changes on the one before, the first on the defaults) and loads the effect (skidoo: its six
// sub-effects into the list, each oscillator's wave table, the interactor block from the first sub-effect, the
// delay lines reset); after each frame it swaps the screens. Every table it copies comes from the VLM core
// (VirtualLightMachine.jag) at run time; our code from what the 68K computes, checked against the emulated RAM
// (vlm_blitcheck, VLM_BLITCHECK: "machinecheck").
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "vlm_params.h"   // Bus

namespace vlm_machine {

constexpr uint32_t kRamSize = 0x200000;

class Machine : public vlm_params::Bus {
 public:
  // core = the VLM core as linked at $192000 (vlm_cart::Core). The RAM as the 68K leaves it before the GPU's first
  // frame, with bank (0-9) / effect (1-9) loaded. False + *err if the core isn't the one we know.
  bool Boot(const std::vector<uint8_t>& core, int bank, int effect, std::string* err);
  // A new effect, as VLM's keypad does it (gm + skidoo).
  void Select(int bank, int effect);
  // After each frame: the screen just drawn is shown, the other drawn next.
  void Swap();
  // Widescreen: both screens become canvases ex columns wider each side and ey rows taller above and below
  // (vlm_geom; multiples of 4, the canvas up to 2 MB), their pictures kept where they overlap. 0, 0 = the Jaguar's.
  void SetGeometry(int32_t ex, int32_t ey);

  uint8_t R8(uint32_t a) override;
  void W8(uint32_t a, uint8_t v) override;

  std::vector<uint8_t> ram = std::vector<uint8_t>(kRamSize);   // main RAM
  std::vector<uint8_t> gpu = std::vector<uint8_t>(0x1000);     // GPU RAM, $F03000
  std::vector<uint8_t> wide;                                    // widescreen canvases, $400000 (SetGeometry)

 private:
  void NewFxobj(uint32_t at);
  void Unpack(int bank);
  void Load(int effect);
  void ResetDelays();
  std::vector<uint32_t> ifx_at_, ifx_value_;   // ifxobj's stores, in order
};

}  // namespace vlm_machine
