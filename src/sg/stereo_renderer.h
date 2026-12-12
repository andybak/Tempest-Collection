#pragma once
#include <d3d9.h>
#include <functional>
#include "gamepad_state.h"

namespace sgstereo {
using Logger = void (*)(const char*, ...);
struct DrawInfo {
  D3DPRIMITIVETYPE primitive;
  UINT count;
  const void* vertices = nullptr;
  UINT stride = 0;
  UINT vertex_count = 0;
  UINT first_vertex = 0;
};
bool OpenXRRequested();
bool ReadGamepad(GamepadState& state);
void Install(IDirect3DDevice9* device, Logger log);
bool Enabled();
HRESULT Draw(IDirect3DDevice9* device, const DrawInfo& info, const std::function<HRESULT()>& original);
void Projection(const D3DMATRIX& projection);
void Present(IDirect3DDevice9* device);
void BeforeReset(IDirect3DDevice9* device);
}  // namespace sgstereo
