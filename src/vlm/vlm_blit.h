// The native VLM: the blits VLM's modules issue, done in memory as the Jaguar's blitter does them (the cases VLM
// uses: 16-bit pixels, pitch 1; copies A1 -> A2 with A1 stepping by pixels, phrases or a fraction - VLM's turned
// feedback - optional clip to A1's window and the shade add; pattern fills of A1). Checked blit by blit against the
// core's accurate blitter (vlm_blitcheck).
#pragma once

#include "vlm_beta.h"     // Blit
#include "vlm_params.h"   // Bus

namespace vlm_blit {

void Execute(vlm_params::Bus& m, const vlm_beta::Blit& b);

// gamma's spans: one line of a Gouraud-shaded pattern fill of A1 (16-bit pixels, clipped to A1's window): each pixel's
// colour byte from the pattern, its intensity byte from the intensity registers stepping by B_IINC - one register in
// pixel mode, four (one per pixel of a phrase) in phrase mode.
constexpr uint32_t kGouraudCmd = 0x00011040;   // CLIP_A1 GOURD PATDSEL
// The pattern and source data registers as the blitter holds them: pixel p (0-3) is bits 16 p .. 16 p + 15. Writing
// the pattern ($F02268 = a, $F0226C = b) gives b << 32 | a; the intensity register of pixel p ($F0227C + 4 p: 8.16)
// puts its integer byte in the pattern's pixel p low byte and its fraction in the source data's pixel p.
struct Span {
  uint32_t a1_base = 0, a1_flags = 0, a1_clip = 0, a1_pixel = 0, count = 0;
  uint64_t patd = 0, srcd = 0;
  uint32_t iinc = 0;   // $F02270
  void Pattern(uint32_t a, uint32_t b) { patd = uint64_t(b) << 32 | a; }
  void Intensity(int p, uint32_t v) {
    const int s = 16 * p;
    patd = (patd & ~(uint64_t(0xFF) << s)) | (uint64_t((v >> 16) & 0xFF) << s);
    srcd = (srcd & ~(uint64_t(0xFFFF) << s)) | (uint64_t(v & 0xFFFF) << s);
  }
};
void Gouraud(vlm_params::Bus& m, const Span& s);

}  // namespace vlm_blit
