// The native VLM: music in, pictures out, without the emulator. Per 60 Hz frame: the music's pairs through the DSP's
// FFT (vlm_fft::Feed: every 7th pair, a new spectrum about 24 times a second), the effect chosen between frames
// (vlm_machine: gm + skidoo), one frame of the GPU's loop (vlm_frame), the screens swapped, then the picture as the
// Jaguar shows it (vlm_picture). Each part checked exact against the emulated VLM (vlm_blitcheck: fftcheck,
// machinecheck=chain - frames on our own RAM from boot - and vlm.exe's VLM_PICCHECK for the picture).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "vlm_fft.h"
#include "vlm_machine.h"
#include "vlm_pad.h"
#include "vlm_picture.h"

namespace vlm_engine {

class Engine {
 public:
  // core = the VLM core (vlm_cart::Info::core). Starts on bank (0-9) / effect (1-9).
  bool Start(const std::vector<uint8_t>& core, int bank, int effect, std::string* err);
  // A new effect, taken at the next frame.
  void Select(int bank, int effect);
  int Bank() const { return bank_; }
  int Effect() const { return effect_; }
  // The music: interleaved 16-bit stereo pairs at 44.1 kHz (the CD's line-in).
  void Push(const int16_t* lr, size_t pairs);
  // The Jaguar pad (vlm_pad::kA ...) for the coming frames; VLM mode on (the d-pad moves the interactor, A / B / C
  // trigger the envelopes; audio control ignores the pad).
  void SetPad(uint32_t pad) { pad_ = pad; }
  void SetVlmMode() { m_.W16(vlm_pad::kVlmMode, 1); }
  // Widescreen: side more columns of picture each side (0 = the Jaguar's 4:3; up to kMaxSide). The canvas grows to
  // match (vlm_geom: square, the view plus the Jaguar's own margins), the pictures kept.
  static constexpr int kMaxSide = 320;
  void SetWide(int side);
  int Side() const { return display_.side; }
  // One frame. False + *why if a module isn't modelled (never, for the 90 effects).
  bool Frame(std::string* why);
  // The picture after the last frame: vlm_picture::kWidth x kHeight, 0x00RRGGBB.
  const std::vector<uint32_t>& Picture() const { return pic_; }
  int Width() const { return display_.Width(); }

  vlm_machine::Machine& Machine() { return m_; }   // (tests; the interactor)

 private:
  vlm_machine::Machine m_;
  vlm_fft::Feed feed_;
  vlm_picture::Display display_;
  std::vector<uint32_t> pic_ = std::vector<uint32_t>(size_t(vlm_picture::kWidth) * vlm_picture::kHeight);
  int bank_ = 0, effect_ = 1, want_bank_ = -1, want_effect_ = 1;
  uint32_t pad_ = 0;
};

}  // namespace vlm_engine
