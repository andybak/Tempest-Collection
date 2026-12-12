// The native VLM: what VLM's 68K does with the pad at each vertical blank (vlm.s symadj, run while no effect load is
// pending). Three envelopes for the Jaguar's A / B / C buttons (attack to $FFFF, decay to the sustain level, held,
// release to 0; rates / levels in the interactor block) into envvals +14 / +12 / +10 - only in VLM mode (vlm_mode
// $1AE02A non-zero), else the buttons count as up and the envelopes fall back. In VLM mode the d-pad also moves the
// interactor: pixcon / piycon, each a position with a speed (acceleration while held, a top speed, friction when let
// go, the position held between two limits unless they're equal), and px / py = the positions' middle 16 bits.
// Our code from what the 68K computes; checked against the emulator (vlm.exe VLM_PADCHECK=1).
#pragma once

#include <cstdint>

#include "vlm_params.h"   // Bus

namespace vlm_pad {

// The Jaguar pad as VLM reads it (pad_now).
constexpr uint32_t kA = 0x20000000, kB = 0x02000000, kC = 0x00002000;
constexpr uint32_t kRight = 0x00800000, kLeft = 0x00400000, kDown = 0x00200000, kUp = 0x00100000;
constexpr uint32_t kVlmMode = 0x1AE02A;   // word: 0 = audio control, 1 = VLM mode

// One vertical blank's work on the machine's RAM.
void Blank(vlm_params::Bus& m, uint32_t pad);

}  // namespace vlm_pad
