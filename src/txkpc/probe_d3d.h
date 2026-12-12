// probe_d3d.h - TXKPC_PROBE_D3D=1 (research, without TXKPC_ARENA): who makes D3D11 buffers and how long they live.
// Hooks the device's CreateBuffer (from D3D11CreateDevice in the exe's imports) and the buffers' Release (their shared
// vtable); logs the first 40 creations (size, usage, bind flags, the calling module + offset) and, from Present, about
// once a second: made, freed, alive, and the made / freed split by calling module (exe, Frogacuda's bridge, other).
#pragma once

namespace probe_d3d {

using CreateBufferFn = HRESULT(STDMETHODCALLTYPE*)(ID3D11Device*, const D3D11_BUFFER_DESC*, const D3D11_SUBRESOURCE_DATA*, ID3D11Buffer**);
using ReleaseFn = ULONG(STDMETHODCALLTYPE*)(IUnknown*);
CreateBufferFn r_cbuf;
ReleaseFn r_release;
long g_made = 0, g_freed = 0, g_by[3] = {}, g_dyn = 0, g_imm = 0;
bool g_on = false;

int WhoCalled(void* ret) {
  HMODULE m = nullptr;
  GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                     static_cast<LPCWSTR>(ret), &m);
  if (m == GetModuleHandleW(nullptr)) return 0;
  if (m == GetModuleHandleW(L"txk_game_capture.dll")) return 1;
  return 2;
}

ULONG STDMETHODCALLTYPE Release(IUnknown* o) {
  const ULONG n = r_release(o);
  if (n == 0) InterlockedIncrement(&g_freed);
  return n;
}
HRESULT STDMETHODCALLTYPE CBuf(ID3D11Device* d, const D3D11_BUFFER_DESC* desc, const D3D11_SUBRESOURCE_DATA* init,
                               ID3D11Buffer** out) {
  void* ret = _ReturnAddress();
  const HRESULT hr = r_cbuf(d, desc, init, out);
  if (SUCCEEDED(hr) && out && *out) {
    const long k = InterlockedIncrement(&g_made);
    const int who = WhoCalled(ret);
    InterlockedIncrement(&g_by[who]);
    if (desc->Usage == D3D11_USAGE_DYNAMIC) InterlockedIncrement(&g_dyn);
    if (desc->Usage == D3D11_USAGE_IMMUTABLE) InterlockedIncrement(&g_imm);
    if (!r_release) {   // the buffers' vtable: Release (2)
      void** vt = *reinterpret_cast<void***>(*out);
      DWORD old;
      VirtualProtect(&vt[2], sizeof(void*), PAGE_READWRITE, &old);
      r_release = reinterpret_cast<ReleaseFn>(vt[2]);
      vt[2] = reinterpret_cast<void*>(&Release);
      VirtualProtect(&vt[2], sizeof(void*), old, &old);
    }
    if (k <= 40) {
      HMODULE m = nullptr;
      GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                         static_cast<LPCWSTR>(ret), &m);
      Log("d3d buffer %ld: %u bytes usage %d bind %x cpu %x init %s from %s+%06x\n", k, desc->ByteWidth,
          int(desc->Usage), desc->BindFlags, desc->CPUAccessFlags, init ? "yes" : "no",
          who == 0 ? "exe" : who == 1 ? "bridge" : "other",
          unsigned(reinterpret_cast<uintptr_t>(ret) - reinterpret_cast<uintptr_t>(m)));
    }
  }
  return hr;
}

using D3DCreateFn = HRESULT(WINAPI*)(IDXGIAdapter*, D3D_DRIVER_TYPE, HMODULE, UINT, const D3D_FEATURE_LEVEL*, UINT, UINT,
                                     ID3D11Device**, D3D_FEATURE_LEVEL*, ID3D11DeviceContext**);
D3DCreateFn r_create;
HRESULT WINAPI Create(IDXGIAdapter* a, D3D_DRIVER_TYPE t, HMODULE m, UINT f, const D3D_FEATURE_LEVEL* fl, UINT n,
                      UINT sdk, ID3D11Device** dev, D3D_FEATURE_LEVEL* got, ID3D11DeviceContext** ctx) {
  const HRESULT hr = r_create(a, t, m, f, fl, n, sdk, dev, got, ctx);
  if (SUCCEEDED(hr) && dev && *dev && !r_cbuf) {
    void** vt = *reinterpret_cast<void***>(*dev);
    DWORD old;
    VirtualProtect(&vt[3], sizeof(void*), PAGE_READWRITE, &old);
    r_cbuf = reinterpret_cast<CreateBufferFn>(vt[3]);
    vt[3] = reinterpret_cast<void*>(&CBuf);
    VirtualProtect(&vt[3], sizeof(void*), old, &old);
    Log("probe_d3d: device hooked at creation\n");
  }
  return hr;
}

void Install() {
  g_on = std::getenv("TXKPC_PROBE_D3D") != nullptr;
  if (g_on && HookImport("d3d11.dll", "D3D11CreateDevice", reinterpret_cast<void*>(&Create), reinterpret_cast<void**>(&r_create)))
    Log("probe_d3d: on\n");
}

void Tick(uint64_t presents) {
  if (!g_on || presents % 120) return;
  const auto base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
  const BYTE* game = *reinterpret_cast<BYTE* const*>(base + 0x19381c);
  const unsigned mode = game ? *reinterpret_cast<const unsigned*>(game + 0x64) : 0;
  Log("probe_d3d %6llu mode %03x buffers made %ld freed %ld alive %ld | by exe %ld bridge %ld other %ld | dynamic %ld immutable %ld\n",
      (unsigned long long)presents, mode, g_made, g_freed, g_made - g_freed, g_by[0], g_by[1], g_by[2], g_dyn, g_imm);
}

}  // namespace probe_d3d
