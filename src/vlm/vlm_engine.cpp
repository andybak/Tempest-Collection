// The native VLM's frame loop (see vlm_engine.h).
#include "vlm_engine.h"

#include "vlm_frame.h"

namespace vlm_engine {

bool Engine::Start(const std::vector<uint8_t>& core, int bank, int effect, std::string* err) {
  if (!m_.Boot(core, bank, effect, err)) return false;
  bank_ = bank, effect_ = effect, want_bank_ = -1;
  const int side = display_.side;
  display_ = vlm_picture::Display{};
  display_.Blank(m_);
  SetWide(side);   // (Boot made the Jaguar's screens)
  return true;
}

void Engine::SetWide(int side) {
  side = side < 0 ? 0 : side > kMaxSide ? kMaxSide : side;
  // The canvas: square, at least the view's width + 58 (the Jaguar's 24 + 34 columns either side of its view).
  int size = 326 + 2 * side + 58;
  if (size < 384) size = 384;
  const int e = ((size - 384) / 2 + 3) & ~3;
  m_.SetGeometry(e, e);
  display_.side = side;
  pic_.assign(size_t(display_.Width()) * vlm_picture::kHeight, 0);
  display_.Render(m_, pic_.data());
}

void Engine::Select(int bank, int effect) { want_bank_ = bank, want_effect_ = effect; }

void Engine::Push(const int16_t* lr, size_t pairs) {
  for (size_t i = 0; i < pairs; ++i) feed_.Push(lr[2 * i], lr[2 * i + 1]);
}

bool Engine::Frame(std::string* why) {
  // The vertical blank before the frame: an effect load (the 68K's action - the pad waits a frame), or the pad.
  if (want_bank_ >= 0) {
    m_.Select(want_bank_, want_effect_);
    bank_ = want_bank_, effect_ = want_effect_, want_bank_ = -1;
  } else {
    vlm_pad::Blank(m_, pad_);
  }
  // psi averages FFT magnitudes 1-4 for bin 0, 2-5 for bin 1 ... (the DSP's longs from $F1B034).
  uint32_t fft[64][4];
  const uint32_t* s = feed_.Spectrum();
  for (int i = 0; i < 64; ++i)
    for (int k = 0; k < 4; ++k) fft[i][k] = s[i + 1 + k];
  const bool ok = vlm_frame::Frame(m_, fft, why);
  m_.Swap();
  display_.Blank(m_);
  display_.Render(m_, pic_.data());
  return ok;
}

}  // namespace vlm_engine
