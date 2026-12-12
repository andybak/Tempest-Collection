#pragma once
#include <d3d9.h>

namespace sgprobe {
using Logger = void (*)(const char*, ...);
// Opt-in, bounded rendering survey; SG_RENDER_PROBE names an existing output directory.
void Install(IDirect3DDevice9* device, Logger logger);
void Present();
bool Enabled();
void Projection(const char* kind, const D3DMATRIX& matrix);
}  // namespace sgprobe
