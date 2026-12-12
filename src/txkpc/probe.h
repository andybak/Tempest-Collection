// probe.h - TXKPC_PROBE=1: what the TxK PC beta allocates and creates while it runs (for save states: what a snapshot
// would have to cover). Counts, per heap, the exe's own HeapAlloc / HeapReAlloc / HeapFree (live bytes too), its
// HeapCreate and CreateThread, FMOD sounds and streams made and released, and D3D11 buffers / textures / views made;
// ProbeTick (from Present) logs them about once a second with the game's screen mode. Included by txkpc_helper.cpp.
#pragma once

namespace probe {

struct HeapCount { HANDLE heap; long long allocs, frees, live, peak; };
HeapCount g_heaps[8];
int g_nheaps = 0;
CRITICAL_SECTION g_cs;
long g_threads = 0, g_heap_creates = 0, g_sounds = 0, g_streams = 0, g_releases = 0;
long g_buffers = 0, g_textures = 0, g_views = 0;
bool g_on = false;

HeapCount& For(HANDLE h) {
  for (int i = 0; i < g_nheaps; ++i)
    if (g_heaps[i].heap == h) return g_heaps[i];
  if (g_nheaps < 7) { g_heaps[g_nheaps] = {h, 0, 0, 0, 0}; return g_heaps[g_nheaps++]; }
  return g_heaps[7];
}

using HeapAllocFn = LPVOID(WINAPI*)(HANDLE, DWORD, SIZE_T);
using HeapFreeFn = BOOL(WINAPI*)(HANDLE, DWORD, LPVOID);
using HeapReAllocFn = LPVOID(WINAPI*)(HANDLE, DWORD, LPVOID, SIZE_T);
using HeapCreateFn = HANDLE(WINAPI*)(DWORD, SIZE_T, SIZE_T);
using CreateThreadFn = HANDLE(WINAPI*)(LPSECURITY_ATTRIBUTES, SIZE_T, LPTHREAD_START_ROUTINE, LPVOID, DWORD, LPDWORD);
HeapAllocFn g_alloc;
HeapFreeFn g_free;
HeapReAllocFn g_realloc;
HeapCreateFn g_create;
CreateThreadFn g_thread;

LPVOID WINAPI Alloc(HANDLE h, DWORD f, SIZE_T n) {
  LPVOID p = g_alloc(h, f, n);
  if (p) {
    EnterCriticalSection(&g_cs);
    HeapCount& c = For(h);
    ++c.allocs;
    c.live += (long long)HeapSize(h, 0, p);
    c.peak = std::max(c.peak, c.live);
    LeaveCriticalSection(&g_cs);
  }
  return p;
}
BOOL WINAPI Free(HANDLE h, DWORD f, LPVOID p) {
  if (p) {
    EnterCriticalSection(&g_cs);
    HeapCount& c = For(h);
    ++c.frees;
    c.live -= (long long)HeapSize(h, 0, p);
    LeaveCriticalSection(&g_cs);
  }
  return g_free(h, f, p);
}
LPVOID WINAPI ReAlloc(HANDLE h, DWORD f, LPVOID p, SIZE_T n) {
  const long long before = p ? (long long)HeapSize(h, 0, p) : 0;
  LPVOID q = g_realloc(h, f, p, n);
  if (q) {
    EnterCriticalSection(&g_cs);
    HeapCount& c = For(h);
    ++c.allocs;
    ++c.frees;
    c.live += (long long)HeapSize(h, 0, q) - before;
    LeaveCriticalSection(&g_cs);
  }
  return q;
}
HANDLE WINAPI Create(DWORD o, SIZE_T i, SIZE_T m) {
  HANDLE h = g_create(o, i, m);
  InterlockedIncrement(&g_heap_creates);
  Log("probe: HeapCreate(%lu, %lu, %lu) = %p\n", o, (unsigned long)i, (unsigned long)m, h);
  return h;
}
HANDLE WINAPI Thread(LPSECURITY_ATTRIBUTES a, SIZE_T s, LPTHREAD_START_ROUTINE f, LPVOID p, DWORD fl, LPDWORD id) {
  InterlockedIncrement(&g_threads);
  const auto base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
  Log("probe: CreateThread start exe+%06x\n", unsigned(reinterpret_cast<uintptr_t>(f) - base));
  return g_thread(a, s, f, p, fl, id);
}

// FMOD's C++ methods (__stdcall, this first).
using CreateSoundFn = int(WINAPI*)(void*, const char*, unsigned, void*, void**);
using ReleaseFn = int(WINAPI*)(void*);
CreateSoundFn g_create_sound, g_create_stream;
ReleaseFn g_sound_release;
int WINAPI CreateSound(void* sys, const char* name, unsigned mode, void* ex, void** s) {
  InterlockedIncrement(&g_sounds);
  return g_create_sound(sys, name, mode, ex, s);
}
int WINAPI CreateStream(void* sys, const char* name, unsigned mode, void* ex, void** s) {
  InterlockedIncrement(&g_streams);
  Log("probe: createStream %s\n", name ? name : "?");
  return g_create_stream(sys, name, mode, ex, s);
}
int WINAPI SoundRelease(void* s) {
  InterlockedIncrement(&g_releases);
  return g_sound_release(s);
}

// D3D11 device: CreateBuffer (3), CreateTexture2D (5), CreateShaderResourceView (7) - counted.
using CreateBufferFn = HRESULT(STDMETHODCALLTYPE*)(ID3D11Device*, const D3D11_BUFFER_DESC*, const D3D11_SUBRESOURCE_DATA*, ID3D11Buffer**);
using CreateTex2DFn = HRESULT(STDMETHODCALLTYPE*)(ID3D11Device*, const D3D11_TEXTURE2D_DESC*, const D3D11_SUBRESOURCE_DATA*, ID3D11Texture2D**);
using CreateSrvFn = HRESULT(STDMETHODCALLTYPE*)(ID3D11Device*, ID3D11Resource*, const D3D11_SHADER_RESOURCE_VIEW_DESC*, ID3D11ShaderResourceView**);
CreateBufferFn g_cbuf;
CreateTex2DFn g_ctex;
CreateSrvFn g_csrv;
HRESULT STDMETHODCALLTYPE CBuf(ID3D11Device* d, const D3D11_BUFFER_DESC* a, const D3D11_SUBRESOURCE_DATA* b, ID3D11Buffer** c) {
  InterlockedIncrement(&g_buffers);
  return g_cbuf(d, a, b, c);
}
HRESULT STDMETHODCALLTYPE CTex(ID3D11Device* d, const D3D11_TEXTURE2D_DESC* a, const D3D11_SUBRESOURCE_DATA* b, ID3D11Texture2D** c) {
  InterlockedIncrement(&g_textures);
  return g_ctex(d, a, b, c);
}
HRESULT STDMETHODCALLTYPE CSrv(ID3D11Device* d, ID3D11Resource* a, const D3D11_SHADER_RESOURCE_VIEW_DESC* b, ID3D11ShaderResourceView** c) {
  InterlockedIncrement(&g_views);
  return g_csrv(d, a, b, c);
}
void HookDevice(ID3D11Device* dev) {
  static bool done = false;
  if (done || !dev) return;
  done = true;
  void** vt = *reinterpret_cast<void***>(dev);
  DWORD old;
  VirtualProtect(&vt[3], sizeof(void*) * 5, PAGE_READWRITE, &old);
  g_cbuf = reinterpret_cast<CreateBufferFn>(vt[3]);
  vt[3] = reinterpret_cast<void*>(&CBuf);
  g_ctex = reinterpret_cast<CreateTex2DFn>(vt[5]);
  vt[5] = reinterpret_cast<void*>(&CTex);
  g_csrv = reinterpret_cast<CreateSrvFn>(vt[7]);
  vt[7] = reinterpret_cast<void*>(&CSrv);
  VirtualProtect(&vt[3], sizeof(void*) * 5, old, &old);
  Log("probe: device hooked (counts from now)\n");
}

void Install() {
  g_on = std::getenv("TXKPC_PROBE") != nullptr;
  if (!g_on) return;
  InitializeCriticalSection(&g_cs);
  HookImport("kernel32.dll", "HeapAlloc", reinterpret_cast<void*>(&Alloc), reinterpret_cast<void**>(&g_alloc));
  HookImport("kernel32.dll", "HeapFree", reinterpret_cast<void*>(&Free), reinterpret_cast<void**>(&g_free));
  HookImport("kernel32.dll", "HeapReAlloc", reinterpret_cast<void*>(&ReAlloc), reinterpret_cast<void**>(&g_realloc));
  HookImport("kernel32.dll", "HeapCreate", reinterpret_cast<void*>(&Create), reinterpret_cast<void**>(&g_create));
  HookImport("kernel32.dll", "CreateThread", reinterpret_cast<void*>(&Thread), reinterpret_cast<void**>(&g_thread));
  HookImport("fmod.dll", "?createSound@System@FMOD@@QAG?AW4FMOD_RESULT@@PBDIPAUFMOD_CREATESOUNDEXINFO@@PAPAVSound@2@@Z",
             reinterpret_cast<void*>(&CreateSound), reinterpret_cast<void**>(&g_create_sound));
  HookImport("fmod.dll", "?createStream@System@FMOD@@QAG?AW4FMOD_RESULT@@PBDIPAUFMOD_CREATESOUNDEXINFO@@PAPAVSound@2@@Z",
             reinterpret_cast<void*>(&CreateStream), reinterpret_cast<void**>(&g_create_stream));
  HookImport("fmod.dll", "?release@Sound@FMOD@@QAG?AW4FMOD_RESULT@@XZ", reinterpret_cast<void*>(&SoundRelease),
             reinterpret_cast<void**>(&g_sound_release));
  Log("probe: on\n");
}

void Tick(IDXGISwapChain* sc, uint64_t presents) {
  if (!g_on) return;
  if (presents == 300) {
    ID3D11Device* d = nullptr;
    if (SUCCEEDED(sc->GetDevice(__uuidof(ID3D11Device), reinterpret_cast<void**>(&d)))) { HookDevice(d); d->Release(); }
  }
  if (presents % 120) return;
  const auto base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
  const BYTE* game = *reinterpret_cast<BYTE* const*>(base + 0x19381c);
  const unsigned mode = game ? *reinterpret_cast<const unsigned*>(game + 0x64) : 0;
  EnterCriticalSection(&g_cs);
  char line[512];
  int n = std::snprintf(line, sizeof(line), "probe %6llu mode %03x snd %ld str %ld rel %ld d3d buf %ld tex %ld srv %ld thr %ld |",
                        (unsigned long long)presents, mode, g_sounds, g_streams, g_releases, g_buffers, g_textures,
                        g_views, g_threads);
  for (int i = 0; i < g_nheaps && n < 480; ++i)
    n += std::snprintf(line + n, sizeof(line) - n, " h%p a%lld f%lld live %lldK", g_heaps[i].heap, g_heaps[i].allocs,
                       g_heaps[i].frees, g_heaps[i].live / 1024);
  LeaveCriticalSection(&g_cs);
  Log("%s\n", line);
}

}  // namespace probe
