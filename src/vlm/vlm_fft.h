// The native VLM: the music analysis VLM's DSP does (Ian's FFT) - the I2S interrupt keeps every 7th stereo sample,
// mixed to mono, until it has 256; the main loop then runs a 256-point fixed-point FFT on them (8.8 twiddles stepped
// by a small table, 32 x 16 products split in two) and writes |re| + |im| of bins 0-127 to DSP RAM $F1B030, where
// psi reads it. Samples that arrive while it computes are dropped. Our code from what the DSP program computes;
// checked against the emulated DSP by vlm_blitcheck ("fftcheck").
#pragma once

#include <cstdint>

namespace vlm_fft {

constexpr int kSamples = 256, kBins = 128;

// The DSP's mono sample from one stereo pair (its mode 0, the one VLM sets).
inline int32_t Mono(int16_t l, int16_t r) { return ((int32_t(l) >> 4) + (int32_t(r) >> 4)) >> 1; }

// One FFT: samples as the interrupt stored them -> the 128 magnitudes (as longs at $F1B030 + 4 k). re / im, if
// given, get the transform itself (DSP RAM $F1B230 / $F1B630 after the run).
void Transform(const uint32_t samples[kSamples], uint32_t out[kBins], uint32_t* re = nullptr, uint32_t* im = nullptr);

// The feed: stereo pairs in (44.1 kHz), every 7th kept, a new spectrum out every 256 kept samples. While the DSP
// computes, the samples that arrive are dropped: in the emulated DSP the next 23 kept ones (fftcheck).
class Feed {
 public:
  explicit Feed(int busy = 23) : busy_kept_(busy) {}
  // True when this pair completed a buffer (the spectrum is new).
  bool Push(int16_t l, int16_t r);
  const uint32_t* Spectrum() const { return out_; }

 private:
  int busy_kept_, busy_ = 0, count_ = 7, n_ = 0;
  uint32_t buf_[kSamples] = {}, out_[kBins] = {};
};

}  // namespace vlm_fft
