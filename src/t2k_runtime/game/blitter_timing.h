#pragma once
#include <cstdint>

namespace tempest2000 {
// The cartridge uses phrase mode for 16-bit transfers. Its indexed and
// true-colour pixel-mode copies have the same measured cost per pixel.
// Dimensions are the hardware counts,
// before clipping, transparency testing or rejection of destination writes.
enum class BlitTransfer { CopyPixels, CopyPhrases, FillPixels, FillPhrases };
struct BlitWork {
    BlitTransfer transfer;
    uint32_t width,height;
    uint64_t master_cycles() const {
        const uint64_t pixels=uint64_t(width)*height;
        const bool copy=transfer==BlitTransfer::CopyPixels || transfer==BlitTransfer::CopyPhrases;
        const bool phrase=transfer==BlitTransfer::CopyPhrases || transfer==BlitTransfer::FillPhrases;
        const auto clocks=pixels*(copy?15:5);
        return phrase?(clocks+3)/4:clocks;
    }
};
}
