// vlm_cart.h - a cartridge that starts the Virtual Light Machine straight in its audio-reactive mode.
//
// VirtualLightMachine.jag (mwenge/vlm's build of the Jaguar CD's boot ROM) holds the VLM core (vlm.abs, linked at
// $192000) inside the CD player front end (cdfront) and the CD BIOS. We don't emulate the CD player: we take the core
// out of the cartridge (found by cdboot1.s's copy loop: lea vlm,a0 / lea $192000,a1 / lea vlmx,a2) and build a new
// cartridge: the original header ($800000-$801FFF, boot address $802000), then a 22-byte stub that copies the core to
// $192000 and jumps to its "audio" entry (vlm.s: the demo mode that reacts to the audio input, $19203E), as cdfront
// does when it hands over to the VLM. The music then arrives through the I2S line-in (core hook vjHostLineIn).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace vlm_cart {

struct Info {
  uint32_t core_size = 0;      // bytes of the VLM core
  uint32_t audio_entry = 0;    // $19203E
  std::vector<uint8_t> core;   // the core as linked at $192000 (unpatched: for the native VLM)
};

// jag: the VirtualLightMachine.jag bytes. Returns the new cartridge (empty + *err on failure).
std::vector<uint8_t> Build(const std::vector<uint8_t>& jag, Info* info, std::string* err);

}  // namespace vlm_cart
