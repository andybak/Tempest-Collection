// The native VLM: the DSP's FFT (see vlm_fft.h).
#include "vlm_fft.h"

namespace vlm_fft {
namespace {

// The twiddle steps per stage (8.8): cos and -sin of pi / 2^(stage - 1), as the DSP's table has them.
constexpr int32_t kStepRe[8] = {-256, 0, 181, 236, 251, 255, 255, 256};
constexpr int32_t kStepIm[8] = {0, -255, -181, -98, -50, -25, -13, -6};

inline int32_t S16(int32_t v) { return int16_t(uint16_t(v)); }

// v * w (w 8.8) as the DSP does it: imult is 16 x 16, so v is split into its top (>> 15) and its low 15 bits.
inline uint32_t Mul(uint32_t v, int32_t w) {
  int32_t hi = S16(int32_t(v) >> 15) * S16(w);
  int32_t lo = S16(int32_t(v << 17 >> 17)) * S16(w);
  return (uint32_t(hi) << 15) + uint32_t(lo);
}

inline uint32_t Rev8(uint32_t i) {
  uint32_t r = 0;
  for (int b = 0; b < 8; b++) r |= ((i >> b) & 1) << (7 - b);
  return r;
}

}  // namespace

void Transform(const uint32_t samples[kSamples], uint32_t out[kBins], uint32_t* re_out, uint32_t* im_out) {
  uint32_t re[kSamples], im[kSamples];
  for (uint32_t i = 0; i < kSamples; i++) {
    re[i] = samples[Rev8(i)];
    im[i] = 0;
  }
  for (int stage = 1; stage <= 8; stage++) {
    const int step = 1 << stage, half = step >> 1;
    int32_t ur = 256, ui = 0;
    for (int j = 0; j < half; j++) {
      for (int k = j; k < kSamples; k += step) {
        const int m = k + half;
        uint32_t tr = uint32_t(int32_t(Mul(re[m], ur) - Mul(im[m], ui)) >> 8);
        uint32_t ti = uint32_t(int32_t(Mul(im[m], ur) + Mul(re[m], ui)) >> 8);
        re[m] = re[k] - tr;
        im[m] = im[k] - ti;
        re[k] += tr;
        im[k] += ti;
      }
      const int32_t wr = kStepRe[stage - 1], wi = kStepIm[stage - 1];
      const int32_t nr = int32_t(uint32_t(S16(ur) * S16(wr)) - uint32_t(S16(ui) * S16(wi))) >> 8;
      const int32_t ni = int32_t(uint32_t(S16(ui) * S16(wr)) + uint32_t(S16(ur) * S16(wi))) >> 8;
      ur = nr;
      ui = ni;
    }
  }
  for (int i = 0; i < kBins; i++) {
    const int32_t a = int32_t(re[i]), b = int32_t(im[i]);
    out[i] = (a < 0 ? 0u - uint32_t(a) : uint32_t(a)) + (b < 0 ? 0u - uint32_t(b) : uint32_t(b));
  }
  if (re_out)
    for (int i = 0; i < kSamples; i++) re_out[i] = re[i];
  if (im_out)
    for (int i = 0; i < kSamples; i++) im_out[i] = im[i];
}

bool Feed::Push(int16_t l, int16_t r) {
  if (--count_ != 0) return false;
  count_ = 7;
  if (busy_ > 0) {
    busy_--;
    return false;
  }
  buf_[n_++] = uint32_t(Mono(l, r));
  if (n_ < kSamples) return false;
  n_ = 0;
  Transform(buf_, out_);
  busy_ = busy_kept_;
  return true;
}

}  // namespace vlm_fft
