// arena.h - the TxK PC beta's heap, made ours (for save states). The game's C runtime makes one private heap
// (HeapCreate at start-up) and every allocation of the game goes there (probe.h: ~104 MB live in play, ~1500
// allocations a second). Its HeapCreate / HeapAlloc / HeapReAlloc / HeapFree / HeapSize / HeapSetInformation imports are
// pointed here: that heap is served from one reserved address range of ours, so its whole state - the blocks and this
// allocator's own bookkeeping, which lives inside the range too - is one contiguous span: a save state copies it, a
// load writes it back (same addresses: every pointer in it stays right). Other heaps (the process heap) pass through.
//
// Allocator: 16-byte headers; size classes (16-byte steps to 1 KB, then 8 per octave); a free list per class; new
// blocks from a bump pointer; freed blocks back to their class (never split or merged: the game's pattern is many small
// short-lived blocks of a few sizes). Committed in 4 MB steps. One lock (the game has two worker threads).
// Included by txkpc_helper.cpp.
#pragma once

#include "miniz.h"

namespace arena {

constexpr size_t kReserve = size_t(512) << 20;   // 512 MB of address space (the exe is not large address aware: 2 GB)
constexpr size_t kCommitStep = size_t(4) << 20;
constexpr uintptr_t kFixedBase = 0x20000000;
constexpr int kClasses = 256;

struct Header {        // 16 bytes before each block
  uint32_t cls;        // size class
  uint32_t size;       // the size asked for (HeapSize)
  uint32_t magic;
  uint32_t next;       // free list link (offset from the base), when free
};
constexpr uint32_t kMagicUsed = 0x7a6b7550, kMagicFree = 0x46524545;

struct State {         // at the start of the range: saved and restored with it
  size_t bump;         // offset of the first unused byte
  size_t committed;
  uint32_t free_head[kClasses];
  uint64_t allocs, frees;
};

uintptr_t ExeBase() { return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)); }
size_t ExeSize() {
  auto* base = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
  return reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew)->OptionalHeader.SizeOfImage;
}

BYTE* g_base = nullptr;
State* g_st = nullptr;
HANDLE g_fake = nullptr;   // the handle the game got for its heap
SRWLOCK g_lock = SRWLOCK_INIT;
bool g_on = false;
std::string g_why;   // the last save / load failure, for the player (the log has the details)

size_t ClassSize(int c) {
  if (c < 64) return size_t(c + 1) * 16;   // 16 .. 1024
  const int o = (c - 64) / 8, k = (c - 64) % 8;
  return (size_t(1024) << o) + ((size_t(1024) << o) / 8) * size_t(k + 1);
}
int ClassOf(size_t n) {
  if (n <= 1024) return int((std::max<size_t>(n, 1) + 15) / 16) - 1;
  for (int c = 64; c < kClasses; ++c)
    if (ClassSize(c) >= n) return c;
  return -1;
}

bool CommitTo(size_t end) {
  while (g_st->committed < end) {
    if (g_st->committed + kCommitStep > kReserve) return false;
    if (!VirtualAlloc(g_base + g_st->committed, kCommitStep, MEM_COMMIT, PAGE_READWRITE)) return false;
    g_st->committed += kCommitStep;
  }
  return true;
}

void* AllocLocked(size_t n, bool zero) {
  const int c = ClassOf(n);
  if (c < 0) return nullptr;
  Header* h;
  if (uint32_t off = g_st->free_head[c]) {
    h = reinterpret_cast<Header*>(g_base + off);
    g_st->free_head[c] = h->next;
  } else {
    const size_t need = sizeof(Header) + ClassSize(c);
    if (!CommitTo(g_st->bump + need)) return nullptr;
    h = reinterpret_cast<Header*>(g_base + g_st->bump);
    g_st->bump += need;
    h->cls = uint32_t(c);
  }
  h->size = uint32_t(n);
  h->magic = kMagicUsed;
  h->next = 0;
  ++g_st->allocs;
  void* p = h + 1;
  if (zero) std::memset(p, 0, n);
  return p;
}
void FreeLocked(void* p) {
  Header* h = static_cast<Header*>(p) - 1;
  if (h->magic != kMagicUsed) return;   // (not ours / twice: ignored)
  h->magic = kMagicFree;
  h->next = g_st->free_head[h->cls];
  g_st->free_head[h->cls] = uint32_t(reinterpret_cast<BYTE*>(h) - g_base);
  ++g_st->frees;
}
bool Ours(const void* p) { return p >= g_base && p < g_base + kReserve; }

using HeapCreateFn = HANDLE(WINAPI*)(DWORD, SIZE_T, SIZE_T);
using HeapAllocFn = LPVOID(WINAPI*)(HANDLE, DWORD, SIZE_T);
using HeapFreeFn = BOOL(WINAPI*)(HANDLE, DWORD, LPVOID);
using HeapReAllocFn = LPVOID(WINAPI*)(HANDLE, DWORD, LPVOID, SIZE_T);
using HeapSizeFn = SIZE_T(WINAPI*)(HANDLE, DWORD, LPCVOID);
using HeapSetInfoFn = BOOL(WINAPI*)(HANDLE, HEAP_INFORMATION_CLASS, PVOID, SIZE_T);
HeapCreateFn r_create;
HeapAllocFn r_alloc;
HeapFreeFn r_free;
HeapReAllocFn r_realloc;
HeapSizeFn r_size;
HeapSetInfoFn r_setinfo;

// Research: the exe's allocations in other heaps (the process heap, via GetProcessHeap) - not in the arena.
struct OtherHeaps { long allocs = 0, frees = 0, live = 0; int64_t bytes = 0, peak = 0; std::map<HANDLE, long> by_heap;
                    std::map<uint32_t, long> by_caller; };
OtherHeaps g_other;
std::map<void*, SIZE_T> g_other_live;
SRWLOCK g_other_lock = SRWLOCK_INIT;
void OtherAlloc(HANDLE h, void* p, SIZE_T n, void* ret) {
  if (!p) return;
  AcquireSRWLockExclusive(&g_other_lock);
  ++g_other.allocs; ++g_other.live; g_other.bytes += n; g_other.peak = std::max(g_other.peak, g_other.bytes);
  ++g_other.by_heap[h];
  ++g_other.by_caller[uint32_t(uintptr_t(ret) - reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)))];
  g_other_live[p] = n;
  ReleaseSRWLockExclusive(&g_other_lock);
}
void OtherFree(void* p) {
  AcquireSRWLockExclusive(&g_other_lock);
  if (auto it = g_other_live.find(p); it != g_other_live.end()) {
    ++g_other.frees; --g_other.live; g_other.bytes -= it->second;
    g_other_live.erase(it);
  }
  ReleaseSRWLockExclusive(&g_other_lock);
}
void LogOtherHeaps() {
  AcquireSRWLockExclusive(&g_other_lock);
  Log("arena: other heaps: %ld allocs, %ld frees, %ld live = %lld bytes (peak %lld); process heap %p\n", g_other.allocs,
      g_other.frees, g_other.live, (long long)g_other.bytes, (long long)g_other.peak, GetProcessHeap());
  for (auto& [h, c] : g_other.by_heap) Log("arena:    heap %p: %ld allocs\n", h, c);
  for (auto& [r, c] : g_other.by_caller) Log("arena:    from exe+%06x: %ld\n", r, c);
  ReleaseSRWLockExclusive(&g_other_lock);
}

// The exe at the same address in every session. The game's heap is full of pointers into the exe (vtables, the
// return addresses its allocator records), and the exe may load anywhere (ASLR: a new place after a reboot or when the
// file is rewritten). Telling those pointers from data that only looks like one is not safe (measured with two saves
// of one moment at two bases: ~170 data words in the exe's range, in the same objects as real pointers - moving them
// broke the enemies). So the exe always runs at its own base, 0x400000: at the C runtime's first call (no loader lock
// any more) a process started from TxK-Desktop.exe writes TxK-Desktop.fixed.exe beside it - the same bytes with the
// "dynamic base" flag cleared (and the manifest) - starts it with the same command line, folder and handles, waits and
// leaves with its exit code. Frogacuda's launcher (which rewrites TxK-Desktop.exe each start) sees no difference.
void RelaunchFixed() {
  wchar_t self[MAX_PATH];
  if (!GetModuleFileNameW(nullptr, self, MAX_PATH)) return;
  const std::filesystem::path exe(self);
  if (exe.filename().wstring().find(L".fixed.") != std::wstring::npos) return;   // we are the copy
  std::ifstream in(exe, std::ios::binary);
  std::vector<char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  if (bytes.size() < 0x400) return;
  const uint32_t pe = *reinterpret_cast<uint32_t*>(&bytes[0x3c]);
  if (pe + 0x60 > bytes.size()) return;
  auto& dllch = *reinterpret_cast<uint16_t*>(&bytes[pe + 24 + 70]);
  dllch &= uint16_t(~IMAGE_DLLCHARACTERISTICS_DYNAMIC_BASE);
  const std::filesystem::path fixed = exe.parent_path() / (exe.stem().wstring() + L".fixed.exe");
  std::error_code ec;
  bool same = std::filesystem::file_size(fixed, ec) == bytes.size() && !ec;
  if (same) {
    std::ifstream f(fixed, std::ios::binary);
    std::vector<char> have((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    same = have == bytes;
  }
  if (!same) {
    std::ofstream out(fixed, std::ios::binary | std::ios::trunc);
    out.write(bytes.data(), std::streamsize(bytes.size()));
    if (!out) { Log("arena: could not write %ls\n", fixed.c_str()); return; }
  }
  std::filesystem::copy_file(exe.wstring() + L".manifest", fixed.wstring() + L".manifest",
                             std::filesystem::copy_options::overwrite_existing, ec);
  STARTUPINFOW si{};
  GetStartupInfoW(&si);
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi{};
  std::wstring cmd = GetCommandLineW();
  if (!CreateProcessW(fixed.c_str(), cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
    Log("arena: could not start %ls (%lu): this session goes on at a random base\n", fixed.c_str(), GetLastError());
    return;
  }
  Log("arena: started %ls (pid %lu); waiting\n", fixed.c_str(), pi.dwProcessId);
  CloseHandle(pi.hThread);
  WaitForSingleObject(pi.hProcess, INFINITE);
  DWORD code = 0;
  GetExitCodeProcess(pi.hProcess, &code);
  TerminateProcess(GetCurrentProcess(), code);
}

HANDLE WINAPI Create(DWORD o, SIZE_T i, SIZE_T m) {
  if (g_fake) return r_create(o, i, m);   // (only the first one: the C runtime's)
  if (ExeBase() != 0x400000) RelaunchFixed();
  g_fake = reinterpret_cast<HANDLE>(uintptr_t(0x7a6b0000));
  Log("arena: the game's heap is ours (HeapCreate %lu %lu %lu)\n", o, (unsigned long)i, (unsigned long)m);
  return g_fake;
}
LPVOID WINAPI Alloc(HANDLE h, DWORD f, SIZE_T n) {
  if (h != g_fake) {
    void* p = r_alloc(h, f, n);
    OtherAlloc(h, p, n, _ReturnAddress());
    return p;
  }
  AcquireSRWLockExclusive(&g_lock);
  void* p = AllocLocked(n, (f & HEAP_ZERO_MEMORY) != 0);
  ReleaseSRWLockExclusive(&g_lock);
  if (!p) Log("arena: OUT OF SPACE (%lu bytes)\n", (unsigned long)n);
  return p;
}
BOOL WINAPI Free(HANDLE h, DWORD f, LPVOID p) {
  if (h != g_fake) {
    OtherFree(p);
    return r_free(h, f, p);
  }
  if (!p) return TRUE;
  if (!Ours(p)) return FALSE;
  AcquireSRWLockExclusive(&g_lock);
  FreeLocked(p);
  ReleaseSRWLockExclusive(&g_lock);
  return TRUE;
}
SIZE_T WINAPI Size(HANDLE h, DWORD f, LPCVOID p) {
  if (h != g_fake) return r_size(h, f, p);
  if (!Ours(p)) return SIZE_T(-1);
  return (static_cast<const Header*>(p) - 1)->size;
}
LPVOID WINAPI ReAlloc(HANDLE h, DWORD f, LPVOID p, SIZE_T n) {
  if (h != g_fake) {
    OtherFree(p);
    void* q = r_realloc(h, f, p, n);
    OtherAlloc(h, q, n, _ReturnAddress());
    return q;
  }
  if (!p) return Alloc(h, f, n);
  if (!Ours(p)) return nullptr;
  AcquireSRWLockExclusive(&g_lock);
  Header* hd = static_cast<Header*>(p) - 1;
  void* q = nullptr;
  if (n <= ClassSize(int(hd->cls))) {   // fits where it is
    if ((f & HEAP_ZERO_MEMORY) && n > hd->size) std::memset(static_cast<BYTE*>(p) + hd->size, 0, n - hd->size);
    hd->size = uint32_t(n);
    q = p;
  } else if (!(f & HEAP_REALLOC_IN_PLACE_ONLY)) {
    q = AllocLocked(n, (f & HEAP_ZERO_MEMORY) != 0);
    if (q) {
      std::memcpy(q, p, hd->size);
      FreeLocked(p);
    }
  }
  ReleaseSRWLockExclusive(&g_lock);
  return q;
}
BOOL WINAPI SetInfo(HANDLE h, HEAP_INFORMATION_CLASS c, PVOID i, SIZE_T n) {
  if (h == g_fake) return TRUE;
  return r_setinfo(h, c, i, n);
}

// Calls from this DLL (the menu's overlay, test screenshots) make D3D objects too: those are not the game's - not
// kept alive (a 33 MB screenshot texture each time filled the 2 GB address space) and not numbered (the menu opened a
// different number of times would shift the creation order).
// (Except while a load makes the game's buffers and views again: those are the game's, tracked like any other - else
// the next save leaves them out and a load of that save meets them stale.)
bool g_loading = false;
bool FromUs(const void* ret) {
  if (g_loading) return false;
  static HMODULE self = [] {
    HMODULE m = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&FromUs), &m);
    return m;
  }();
  HMODULE m = nullptr;
  GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                     static_cast<LPCWSTR>(ret), &m);
  return m == self;
}

// The session's outside objects, in creation order (research: what the saved memory points at outside the arena).
// kind: a D3D device method's vtable index (3 buffer .. 27 deferred context), 100 device, 101 immediate context,
// 102 swap chain, 200 FMOD system, 201 sound, 202 stream (name kept).
struct Obj { int kind; uint32_t ptr; std::string name; };
std::vector<Obj> g_objs;
SRWLOCK g_obj_lock = SRWLOCK_INIT;
void Record(int kind, const void* p, const char* name = nullptr) {
  if (!p) return;
  AcquireSRWLockExclusive(&g_obj_lock);
  g_objs.push_back({kind, uint32_t(uintptr_t(p)), name ? name : ""});
  ReleaseSRWLockExclusive(&g_obj_lock);
}
void RecordOnce(int kind, const void* p) {
  AcquireSRWLockExclusive(&g_obj_lock);
  bool seen = false;
  for (const Obj& o : g_objs) seen |= o.kind == kind && o.ptr == uint32_t(uintptr_t(p));
  ReleaseSRWLockExclusive(&g_obj_lock);
  if (!seen) Record(kind, p);
}

// RECIPES (2026-12-07): shaders, input layouts and state objects are made the first time the game draws something
// (the owner's state saved in a warp had 9 the loading session at the title hadn't made yet: stale pointers after the
// load). Each one's inputs are kept (bytecode / description) and the object kept alive; a state carries them, and a
// load maps an old object to this session's one with the same recipe, or makes it from the recipe.
// kind -> 11 input layout, 12 vertex / 13 geometry / 15 pixel / 16 hull / 17 domain / 18 compute shader, 20 blend /
// 21 depth-stencil / 22 rasterizer / 23 sampler state.
std::unordered_map<uint32_t, std::pair<int, std::string>> g_recipes;   // object -> (kind, recipe)
constexpr uint32_t kRecipeMagic = 0x31504352;                          // "RCP1"
bool RecipeKind(int k) { return k == 11 || (k >= 12 && k <= 18 && k != 14) || (k >= 20 && k <= 23); }
void KeepRecipe(int kind, void* obj, void* a, void* b, void* c, void* d) {
  if (!obj || !RecipeKind(kind)) return;
  std::string r;
  auto put = [&](const void* p, size_t n) { r.append(static_cast<const char*>(p), n); };
  if (kind == 11) {   // (descs, count, bytecode, length)
    const auto* e = static_cast<const D3D11_INPUT_ELEMENT_DESC*>(a);
    const uint32_t n = uint32_t(uintptr_t(b));
    put(&n, 4);
    for (uint32_t i = 0; i < n; ++i) {
      const uint32_t len = uint32_t(std::strlen(e[i].SemanticName));
      put(&len, 4);
      put(e[i].SemanticName, len);
      const uint32_t f[6] = {e[i].SemanticIndex, uint32_t(e[i].Format), e[i].InputSlot, e[i].AlignedByteOffset,
                             uint32_t(e[i].InputSlotClass), e[i].InstanceDataStepRate};
      put(f, sizeof(f));
    }
    put(c, uint32_t(uintptr_t(d)));
  } else if (kind <= 18) {   // (bytecode, length, class linkage)
    if (c) return;           // (a class linkage can't be made again: none seen)
    put(a, uint32_t(uintptr_t(b)));
  } else {
    static const size_t kSize[] = {sizeof(D3D11_BLEND_DESC), sizeof(D3D11_DEPTH_STENCIL_DESC),
                                   sizeof(D3D11_RASTERIZER_DESC), sizeof(D3D11_SAMPLER_DESC)};
    put(a, kSize[kind - 20]);
  }
  static_cast<IUnknown*>(obj)->AddRef();   // (kept alive: a state may point at it)
  AcquireSRWLockExclusive(&g_obj_lock);
  g_recipes[uint32_t(uintptr_t(obj))] = {kind, std::move(r)};
  ReleaseSRWLockExclusive(&g_obj_lock);
}
// Makes an object from a recipe on the device (through the hooked methods: recorded + recipe kept, as the game's while
// g_loading). Null if it fails.
void* MakeFromRecipe(ID3D11Device* dev, int kind, const std::string& r) {
  void* out = nullptr;
  const char* p = r.data();
  HRESULT hr = E_FAIL;
  if (kind == 11) {
    if (r.size() < 4) return nullptr;
    uint32_t n;
    std::memcpy(&n, p, 4);
    size_t o = 4;
    std::vector<std::string> names(n);
    std::vector<D3D11_INPUT_ELEMENT_DESC> e(n);
    for (uint32_t i = 0; i < n; ++i) {
      uint32_t len, f[6];
      if (o + 4 > r.size()) return nullptr;
      std::memcpy(&len, p + o, 4);
      o += 4;
      if (o + len + sizeof(f) > r.size()) return nullptr;
      names[i].assign(p + o, len);
      o += len;
      std::memcpy(f, p + o, sizeof(f));
      o += sizeof(f);
      e[i] = {nullptr, f[0], DXGI_FORMAT(f[1]), f[2], f[3], D3D11_INPUT_CLASSIFICATION(f[4]), f[5]};
    }
    for (uint32_t i = 0; i < n; ++i) e[i].SemanticName = names[i].c_str();
    hr = dev->CreateInputLayout(e.data(), n, p + o, r.size() - o, reinterpret_cast<ID3D11InputLayout**>(&out));
  } else if (kind == 12) hr = dev->CreateVertexShader(p, r.size(), nullptr, reinterpret_cast<ID3D11VertexShader**>(&out));
  else if (kind == 13) hr = dev->CreateGeometryShader(p, r.size(), nullptr, reinterpret_cast<ID3D11GeometryShader**>(&out));
  else if (kind == 15) hr = dev->CreatePixelShader(p, r.size(), nullptr, reinterpret_cast<ID3D11PixelShader**>(&out));
  else if (kind == 16) hr = dev->CreateHullShader(p, r.size(), nullptr, reinterpret_cast<ID3D11HullShader**>(&out));
  else if (kind == 17) hr = dev->CreateDomainShader(p, r.size(), nullptr, reinterpret_cast<ID3D11DomainShader**>(&out));
  else if (kind == 18) hr = dev->CreateComputeShader(p, r.size(), nullptr, reinterpret_cast<ID3D11ComputeShader**>(&out));
  else if (kind == 20 && r.size() == sizeof(D3D11_BLEND_DESC))
    hr = dev->CreateBlendState(reinterpret_cast<const D3D11_BLEND_DESC*>(p), reinterpret_cast<ID3D11BlendState**>(&out));
  else if (kind == 21 && r.size() == sizeof(D3D11_DEPTH_STENCIL_DESC))
    hr = dev->CreateDepthStencilState(reinterpret_cast<const D3D11_DEPTH_STENCIL_DESC*>(p),
                                      reinterpret_cast<ID3D11DepthStencilState**>(&out));
  else if (kind == 22 && r.size() == sizeof(D3D11_RASTERIZER_DESC))
    hr = dev->CreateRasterizerState(reinterpret_cast<const D3D11_RASTERIZER_DESC*>(p),
                                    reinterpret_cast<ID3D11RasterizerState**>(&out));
  else if (kind == 23 && r.size() == sizeof(D3D11_SAMPLER_DESC))
    hr = dev->CreateSamplerState(reinterpret_cast<const D3D11_SAMPLER_DESC*>(p), reinterpret_cast<ID3D11SamplerState**>(&out));
  return SUCCEEDED(hr) ? out : nullptr;
}

// Any other device Create method: every argument is 4 bytes on x86 and the object comes back through the last one.
template <int I, int N> struct DevHook;
#define TXKPC_DEVHOOK(N, PARAMS, ARGS, RARGS)                                                                \
  template <int I> struct DevHook<I, N> {                                                                    \
    static inline HRESULT(STDMETHODCALLTYPE* real)(ID3D11Device* PARAMS, void**) = nullptr;                   \
    static HRESULT STDMETHODCALLTYPE Fn(ID3D11Device* d PARAMS, void** out) {                                 \
      const HRESULT hr = real(d ARGS, out);                                                                   \
      if (SUCCEEDED(hr) && out && !FromUs(_ReturnAddress())) {                                                \
        Record(I, *out);                                                                                      \
        KeepRecipe(I, *out, RARGS);                                                                           \
      }                                                                                                       \
      return hr;                                                                                              \
    }                                                                                                         \
  };
#define TXKPC_C ,
TXKPC_DEVHOOK(0, , , nullptr TXKPC_C nullptr TXKPC_C nullptr TXKPC_C nullptr)
TXKPC_DEVHOOK(1, TXKPC_C void* a, TXKPC_C a, a TXKPC_C nullptr TXKPC_C nullptr TXKPC_C nullptr)
TXKPC_DEVHOOK(2, TXKPC_C void* a TXKPC_C void* b, TXKPC_C a TXKPC_C b, a TXKPC_C b TXKPC_C nullptr TXKPC_C nullptr)
TXKPC_DEVHOOK(3, TXKPC_C void* a TXKPC_C void* b TXKPC_C void* c, TXKPC_C a TXKPC_C b TXKPC_C c,
              a TXKPC_C b TXKPC_C c TXKPC_C nullptr)
TXKPC_DEVHOOK(4, TXKPC_C void* a TXKPC_C void* b TXKPC_C void* c TXKPC_C void* d2, TXKPC_C a TXKPC_C b TXKPC_C c TXKPC_C d2,
              a TXKPC_C b TXKPC_C c TXKPC_C d2)
TXKPC_DEVHOOK(8, TXKPC_C void* a TXKPC_C void* b TXKPC_C void* c TXKPC_C void* d2 TXKPC_C void* e TXKPC_C void* f
                     TXKPC_C void* g TXKPC_C void* h,
              TXKPC_C a TXKPC_C b TXKPC_C c TXKPC_C d2 TXKPC_C e TXKPC_C f TXKPC_C g TXKPC_C h,
              nullptr TXKPC_C nullptr TXKPC_C nullptr TXKPC_C nullptr)
#undef TXKPC_C
#undef TXKPC_DEVHOOK
template <int I, int N> void HookDev(void** vt) {
  DevHook<I, N>::real = reinterpret_cast<decltype(DevHook<I, N>::real)>(vt[I]);
  vt[I] = reinterpret_cast<void*>(&DevHook<I, N>::Fn);
}

// D3D objects. Buffers (all dynamic vertex / constant buffers made at one place in the exe, ~150 a second on the title,
// 37-52 alive: probe_d3d.h) are TRACKED: the live ones with their description; a save reads their contents back and a
// load makes them again (new pointers, swapped in). 2D textures and views (made at start-up only) are KEPT ALIVE
// (one more reference never given back). Sound::release does nothing (a state may point at the last track's stream).
using CreateBufferFn = HRESULT(STDMETHODCALLTYPE*)(ID3D11Device*, const D3D11_BUFFER_DESC*, const D3D11_SUBRESOURCE_DATA*, ID3D11Buffer**);
using CreateTex2DFn = HRESULT(STDMETHODCALLTYPE*)(ID3D11Device*, const D3D11_TEXTURE2D_DESC*, const D3D11_SUBRESOURCE_DATA*, ID3D11Texture2D**);
using CreateSrvFn = HRESULT(STDMETHODCALLTYPE*)(ID3D11Device*, ID3D11Resource*, const D3D11_SHADER_RESOURCE_VIEW_DESC*, ID3D11ShaderResourceView**);
CreateBufferFn r_cbuf;
CreateTex2DFn r_ctex;
CreateSrvFn r_csrv;
long g_kept = 0;
ID3D11Device* g_device = nullptr;
struct LiveBuf { D3D11_BUFFER_DESC desc; };
std::map<ID3D11Buffer*, LiveBuf> g_bufs;
SRWLOCK g_buf_lock = SRWLOCK_INIT;
using ReleaseFn = ULONG(STDMETHODCALLTYPE*)(IUnknown*);
ReleaseFn r_buf_release;
ULONG STDMETHODCALLTYPE BufRelease(IUnknown* o) {
  const ULONG n = r_buf_release(o);
  if (n == 0) {
    AcquireSRWLockExclusive(&g_buf_lock);
    g_bufs.erase(reinterpret_cast<ID3D11Buffer*>(o));
    ReleaseSRWLockExclusive(&g_buf_lock);
  }
  return n;
}
HRESULT STDMETHODCALLTYPE KeepBuf(ID3D11Device* d, const D3D11_BUFFER_DESC* a, const D3D11_SUBRESOURCE_DATA* b, ID3D11Buffer** c) {
  const HRESULT hr = r_cbuf(d, a, b, c);
  if (SUCCEEDED(hr) && c && *c && !FromUs(_ReturnAddress())) {
    if (!r_buf_release) {   // the buffers' shared vtable: Release (2)
      void** vt = *reinterpret_cast<void***>(*c);
      DWORD old;
      VirtualProtect(&vt[2], sizeof(void*), PAGE_READWRITE, &old);
      r_buf_release = reinterpret_cast<ReleaseFn>(vt[2]);
      vt[2] = reinterpret_cast<void*>(&BufRelease);
      VirtualProtect(&vt[2], sizeof(void*), old, &old);
    }
    AcquireSRWLockExclusive(&g_buf_lock);
    g_bufs[*c] = {*a};
    ReleaseSRWLockExclusive(&g_buf_lock);
    Record(3, *c);
  }
  return hr;
}
HRESULT STDMETHODCALLTYPE KeepTex(ID3D11Device* d, const D3D11_TEXTURE2D_DESC* a, const D3D11_SUBRESOURCE_DATA* b, ID3D11Texture2D** c) {
  const HRESULT hr = r_ctex(d, a, b, c);
  if (SUCCEEDED(hr) && c && *c && !FromUs(_ReturnAddress())) { (*c)->AddRef(); ++g_kept; Record(5, *c); }
  return hr;
}
HRESULT STDMETHODCALLTYPE KeepSrv(ID3D11Device* d, ID3D11Resource* a, const D3D11_SHADER_RESOURCE_VIEW_DESC* b, ID3D11ShaderResourceView** c) {
  const HRESULT hr = r_csrv(d, a, b, c);
  if (SUCCEEDED(hr) && c && *c && !FromUs(_ReturnAddress())) { (*c)->AddRef(); ++g_kept; Record(7, *c); }
  return hr;
}
// Render target views: the one kind besides buffers the game makes during play (created and released over and over;
// a load after a level change met a stale one: crash). The live ones are kept with their resource and description; a
// load makes them again on that resource's counterpart.
struct LiveRtv { ID3D11Resource* res; bool has_desc; D3D11_RENDER_TARGET_VIEW_DESC desc; };
std::map<ID3D11RenderTargetView*, LiveRtv> g_rtvs;
using CreateRtvFn = HRESULT(STDMETHODCALLTYPE*)(ID3D11Device*, ID3D11Resource*, const D3D11_RENDER_TARGET_VIEW_DESC*,
                                                 ID3D11RenderTargetView**);
CreateRtvFn r_crtv;
ReleaseFn r_rtv_release;
ULONG STDMETHODCALLTYPE RtvRelease(IUnknown* o) {
  const ULONG n = r_rtv_release(o);
  if (n == 0) {
    AcquireSRWLockExclusive(&g_buf_lock);
    g_rtvs.erase(reinterpret_cast<ID3D11RenderTargetView*>(o));
    ReleaseSRWLockExclusive(&g_buf_lock);
  }
  return n;
}
HRESULT STDMETHODCALLTYPE KeepRtv(ID3D11Device* d, ID3D11Resource* r, const D3D11_RENDER_TARGET_VIEW_DESC* desc,
                                  ID3D11RenderTargetView** out) {
  const HRESULT hr = r_crtv(d, r, desc, out);
  if (SUCCEEDED(hr) && out && *out && !FromUs(_ReturnAddress())) {
    if (!r_rtv_release) {
      void** vt = *reinterpret_cast<void***>(*out);
      DWORD old;
      VirtualProtect(&vt[2], sizeof(void*), PAGE_READWRITE, &old);
      r_rtv_release = reinterpret_cast<ReleaseFn>(vt[2]);
      vt[2] = reinterpret_cast<void*>(&RtvRelease);
      VirtualProtect(&vt[2], sizeof(void*), old, &old);
    }
    AcquireSRWLockExclusive(&g_buf_lock);
    g_rtvs[*out] = {r, desc != nullptr, desc ? *desc : D3D11_RENDER_TARGET_VIEW_DESC{}};
    ReleaseSRWLockExclusive(&g_buf_lock);
    Record(9, *out);
  }
  return hr;
}
using D3DCreateFn = HRESULT(WINAPI*)(IDXGIAdapter*, D3D_DRIVER_TYPE, HMODULE, UINT, const D3D_FEATURE_LEVEL*, UINT, UINT,
                                     ID3D11Device**, D3D_FEATURE_LEVEL*, ID3D11DeviceContext**);
D3DCreateFn r_d3dcreate;
HRESULT WINAPI D3DCreate(IDXGIAdapter* a, D3D_DRIVER_TYPE t, HMODULE m, UINT f, const D3D_FEATURE_LEVEL* fl, UINT n,
                         UINT sdk, ID3D11Device** dev, D3D_FEATURE_LEVEL* got, ID3D11DeviceContext** ctx) {
  const HRESULT hr = r_d3dcreate(a, t, m, f, fl, n, sdk, dev, got, ctx);
  if (SUCCEEDED(hr) && dev && *dev && !r_cbuf) {
    g_device = *dev;
    void** vt = *reinterpret_cast<void***>(*dev);
    DWORD old;
    VirtualProtect(&vt[3], sizeof(void*) * 5, PAGE_READWRITE, &old);
    r_cbuf = reinterpret_cast<CreateBufferFn>(vt[3]);
    vt[3] = reinterpret_cast<void*>(&KeepBuf);
    r_ctex = reinterpret_cast<CreateTex2DFn>(vt[5]);
    vt[5] = reinterpret_cast<void*>(&KeepTex);
    r_csrv = reinterpret_cast<CreateSrvFn>(vt[7]);
    vt[7] = reinterpret_cast<void*>(&KeepSrv);
    VirtualProtect(&vt[3], sizeof(void*) * 5, old, &old);
    VirtualProtect(&vt[4], sizeof(void*) * 24, PAGE_READWRITE, &old);
    HookDev<4, 2>(vt); HookDev<6, 2>(vt);
    HookDev<8, 2>(vt); HookDev<10, 2>(vt);
    r_crtv = reinterpret_cast<CreateRtvFn>(vt[9]);
    vt[9] = reinterpret_cast<void*>(&KeepRtv);
    HookDev<11, 4>(vt);
    HookDev<12, 3>(vt); HookDev<13, 3>(vt); HookDev<14, 8>(vt); HookDev<15, 3>(vt); HookDev<16, 3>(vt);
    HookDev<17, 3>(vt); HookDev<18, 3>(vt); HookDev<19, 0>(vt);
    HookDev<20, 1>(vt); HookDev<21, 1>(vt); HookDev<22, 1>(vt); HookDev<23, 1>(vt); HookDev<24, 1>(vt);
    HookDev<25, 1>(vt); HookDev<26, 1>(vt); HookDev<27, 1>(vt);
    VirtualProtect(&vt[4], sizeof(void*) * 24, old, &old);
    Record(100, *dev);
    if (ctx) Record(101, *ctx);
    Log("arena: D3D buffers tracked, textures / views kept alive, from device creation\n");
  }
  return hr;
}
using SoundReleaseFn = int(WINAPI*)(void*);
SoundReleaseFn r_sound_release;
long g_releases_skipped = 0;
// Research (TXKPC_SNDLOG=1): the music's FMOD calls, by Present.
const bool g_sndlog = std::getenv("TXKPC_SNDLOG") != nullptr;
std::set<void*> g_streams, g_music_ch;
int g_sndlog_n = 0;
#define SNDLOG(...) do { if (g_sndlog && g_sndlog_n++ < 400) Log(__VA_ARGS__); } while (0)
int WINAPI SoundRelease(void* snd) {
  ++g_releases_skipped;
  if (g_streams.count(snd)) SNDLOG("snd %llu: release stream %p (held back)\n", (unsigned long long)g_presents, snd);
  return 0;   // FMOD_OK, the sound stays
}
using PlaySoundFn = int(WINAPI*)(void*, void*, void*, bool, void**);
PlaySoundFn r_play_sound;
void* g_cur_ch = nullptr;   // the music: the channel of the last stream the game played (a save records it)
int WINAPI PlaySoundHook(void* sys, void* snd, void* group, bool paused, void** ch) {
  const int r = r_play_sound(sys, snd, group, paused, ch);
  if (g_streams.count(snd)) {
    if (r == 0 && ch && *ch) {
      g_music_ch.insert(*ch);
      g_cur_ch = *ch;
    }
    SNDLOG("snd %llu: playSound stream %p paused %d -> channel %p (%d)\n", (unsigned long long)g_presents, snd,
           int(paused), ch ? *ch : nullptr, r);
  }
  return r;
}
using SetPausedFn = int(WINAPI*)(void*, bool);
SetPausedFn r_set_paused;
int WINAPI SetPausedHook(void* ch, bool p) {
  if (g_music_ch.count(ch)) SNDLOG("snd %llu: setPaused %p %d\n", (unsigned long long)g_presents, ch, int(p));
  return r_set_paused(ch, p);
}
using SetVolumeFn = int(WINAPI*)(void*, float);
SetVolumeFn r_set_volume;
int WINAPI SetVolumeHook(void* ch, float v) {
  static void* last_ch = nullptr;
  static float last_v = -1;
  if (g_music_ch.count(ch) && (ch != last_ch || std::fabs(v - last_v) > 0.05f || (v == 0) != (last_v == 0))) {
    SNDLOG("snd %llu: setVolume %p %.2f\n", (unsigned long long)g_presents, ch, v);
    last_ch = ch;
    last_v = v;
  }
  return r_set_volume(ch, v);
}
using SetModeFn = int(WINAPI*)(void*, unsigned);
SetModeFn r_ch_set_mode, r_snd_set_mode;
int WINAPI ChSetModeHook(void* ch, unsigned m) {
  if (g_music_ch.count(ch)) SNDLOG("snd %llu: Channel::setMode %p %08x\n", (unsigned long long)g_presents, ch, m);
  return r_ch_set_mode(ch, m);
}
int WINAPI SndSetModeHook(void* snd, unsigned m) {
  if (g_streams.count(snd)) SNDLOG("snd %llu: Sound::setMode %p %08x\n", (unsigned long long)g_presents, snd, m);
  return r_snd_set_mode(snd, m);
}

using CreateSoundFn = int(WINAPI*)(void*, const char*, unsigned, void*, void**);
CreateSoundFn r_create_sound, r_create_stream;
int WINAPI CreateSound(void* sys, const char* name, unsigned mode, void* ex, void** out) {
  const int r = r_create_sound(sys, name, mode, ex, out);
  if (r == 0 && out) Record(201, *out, (mode & 0x800) ? "(memory)" : name);   // FMOD_OPENMEMORY 0x800
  return r;
}
int WINAPI CreateStream(void* sys, const char* name, unsigned mode, void* ex, void** out) {
  const int r = r_create_stream(sys, name, mode, ex, out);
  if (r == 0 && out) Record(202, *out, (mode & 0x800) ? "(memory)" : name);
  if (r == 0 && out) {
    g_streams.insert(*out);
    SNDLOG("snd %llu: createStream %s mode %08x -> %p\n", (unsigned long long)g_presents,
           (mode & 0x800) ? "(memory)" : name, mode, *out);
  }
  return r;
}

// ---- the music in a state (owner, 2026-12-04: "when we load a save, the music keeps playing unbroken ... levels are
// playing the wrong music"). The game plays each track as a looping stream: at a track change it pauses the old
// channel, releases the stream (held back above), makes the next stream and plays it (TXKPC_SNDLOG). A load put back
// the game's memory - its channel handle too - but the channel playing was this session's, which nothing pointed at
// any more: it played on, and the saved track never started. So a save records the music channel (its handle, stream,
// position, volume, paused) after the objects; a load pauses this session's music channels, plays the saved stream on
// a new channel from the saved position and maps the saved handle to it. States without the record: as before.
struct MusicRec {
  uint32_t magic = 0x4353554d;   // "MUSC"
  uint32_t ch = 0, snd = 0, pos_ms = 0;
  float vol = 1;
  uint32_t paused = 0, playing = 0;
};
template <class F> F Fmod(const char* name) {
  HMODULE m = GetModuleHandleA("fmod.dll");
  return m ? reinterpret_cast<F>(GetProcAddress(m, name)) : nullptr;
}
struct FmodCalls {
  int(WINAPI* is_playing)(void*, bool*) = Fmod<decltype(is_playing)>("?isPlaying@ChannelControl@FMOD@@QAG?AW4FMOD_RESULT@@PA_N@Z");
  int(WINAPI* get_paused)(void*, bool*) = Fmod<decltype(get_paused)>("?getPaused@ChannelControl@FMOD@@QAG?AW4FMOD_RESULT@@PA_N@Z");
  int(WINAPI* set_paused)(void*, bool) = Fmod<decltype(set_paused)>("?setPaused@ChannelControl@FMOD@@QAG?AW4FMOD_RESULT@@_N@Z");
  int(WINAPI* get_volume)(void*, float*) = Fmod<decltype(get_volume)>("?getVolume@ChannelControl@FMOD@@QAG?AW4FMOD_RESULT@@PAM@Z");
  int(WINAPI* set_volume)(void*, float) = Fmod<decltype(set_volume)>("?setVolume@ChannelControl@FMOD@@QAG?AW4FMOD_RESULT@@M@Z");
  int(WINAPI* get_position)(void*, unsigned*, unsigned) =
      Fmod<decltype(get_position)>("?getPosition@Channel@FMOD@@QAG?AW4FMOD_RESULT@@PAII@Z");
  int(WINAPI* set_position)(void*, unsigned, unsigned) =
      Fmod<decltype(set_position)>("?setPosition@Channel@FMOD@@QAG?AW4FMOD_RESULT@@II@Z");
  int(WINAPI* get_sound)(void*, void**) = Fmod<decltype(get_sound)>("?getCurrentSound@Channel@FMOD@@QAG?AW4FMOD_RESULT@@PAPAVSound@2@@Z");
  int(WINAPI* play)(void*, void*, void*, bool, void**) =
      Fmod<decltype(play)>("?playSound@System@FMOD@@QAG?AW4FMOD_RESULT@@PAVSound@2@PAVChannelGroup@2@_NPAPAVChannel@2@@Z");
  bool ok() const {
    return is_playing && get_paused && set_paused && get_volume && set_volume && get_position && set_position && get_sound && play;
  }
};
const FmodCalls& Fm() {
  static const FmodCalls f;
  return f;
}
MusicRec CurrentMusic() {
  MusicRec m;
  const FmodCalls& f = Fm();
  bool playing = false, paused = false;
  void* snd = nullptr;
  if (!g_cur_ch || !f.ok() || f.is_playing(g_cur_ch, &playing) != 0 || !playing || f.get_sound(g_cur_ch, &snd) != 0)
    return m;
  unsigned pos = 0;
  float vol = 1;
  f.get_position(g_cur_ch, &pos, 1 /* FMOD_TIMEUNIT_MS */);
  f.get_volume(g_cur_ch, &vol);
  f.get_paused(g_cur_ch, &paused);
  m.ch = uint32_t(uintptr_t(g_cur_ch));
  m.snd = uint32_t(uintptr_t(snd));
  m.pos_ms = pos;
  m.vol = vol;
  m.paused = paused;
  m.playing = 1;
  return m;
}

// (TXKPC_SNDLOG) every 600 Presents: the music channels heard (playing, not paused).
void MusicReport() {
  if (!g_sndlog || g_presents % 600 || !Fm().ok()) return;
  std::string out;
  for (void* c : g_music_ch) {
    bool pl = false, pa = true;
    void* snd = nullptr;
    if (Fm().is_playing(c, &pl) != 0 || !pl || Fm().get_paused(c, &pa) != 0 || pa) continue;
    Fm().get_sound(c, &snd);
    std::string name = "?";
    for (const Obj& o : g_objs)
      if (o.kind == 202 && o.ptr == uint32_t(uintptr_t(snd))) name = o.name.substr(o.name.find_last_of('\\') + 1);
    char b[160];
    std::snprintf(b, sizeof(b), " %p (%s)", c, name.c_str());
    out += b;
  }
  Log("snd %llu: heard:%s\n", (unsigned long long)g_presents, out.empty() ? " none" : out.c_str());
}

// Research: a crash after a load, logged (where, what it touched, the registers, return addresses on the stack).
LONG CALLBACK CrashLog(EXCEPTION_POINTERS* e) {
  const DWORD code = e->ExceptionRecord->ExceptionCode;
  if (code != EXCEPTION_ACCESS_VIOLATION && code != EXCEPTION_ILLEGAL_INSTRUCTION && code != STATUS_STACK_BUFFER_OVERRUN &&
      code != EXCEPTION_INT_DIVIDE_BY_ZERO && code != 0xc0000409)
    return EXCEPTION_CONTINUE_SEARCH;
  static bool once = false;
  if (once) return EXCEPTION_CONTINUE_SEARCH;
  once = true;
  const uintptr_t exe = ExeBase();
  auto rel = [&](uintptr_t a) -> std::string {
    HMODULE m = nullptr;
    char full[MAX_PATH] = "?";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCSTR>(a), &m))
      GetModuleFileNameA(m, full, MAX_PATH);
    else return "";
    const char* b = std::strrchr(full, '\\');
    char out[300];
    std::snprintf(out, sizeof(out), "%s+%x", b ? b + 1 : full, unsigned(a - uintptr_t(m)));
    return out;
  };
  const CONTEXT* c = e->ContextRecord;
  Log("CRASH %08lx at %08x (%s)", code, unsigned(uintptr_t(e->ExceptionRecord->ExceptionAddress)),
      rel(uintptr_t(e->ExceptionRecord->ExceptionAddress)).c_str());
  if (e->ExceptionRecord->NumberParameters >= 2)
    Log(" %s %08x", e->ExceptionRecord->ExceptionInformation[0] ? "writing" : "reading",
        unsigned(e->ExceptionRecord->ExceptionInformation[1]));
  Log("\n  eax %08lx ebx %08lx ecx %08lx edx %08lx esi %08lx edi %08lx ebp %08lx esp %08lx\n", c->Eax, c->Ebx, c->Ecx,
      c->Edx, c->Esi, c->Edi, c->Ebp, c->Esp);
  const uint32_t* sp = reinterpret_cast<const uint32_t*>(uintptr_t(c->Esp));
  int shown = 0;
  for (int i = 0; i < 2048 && shown < 14; ++i) {
    MEMORY_BASIC_INFORMATION mi{};
    if (!VirtualQuery(sp + i, &mi, sizeof(mi)) || mi.State != MEM_COMMIT) break;
    const uint32_t v = sp[i];
    if (v >= exe && v < exe + ExeSize()) { Log("  stack+%03x: exe+%x\n", i * 4, unsigned(v - exe)); ++shown; }
  }
  (void)exe;
  return EXCEPTION_CONTINUE_SEARCH;
}

// The same heap layout every session. Start-up and play allocate the same blocks in the same order (measured: three
// sessions saved at the same moment had all 63435 blocks alike), but the C runtime copies the environment into the
// heap first, and any difference there (a variable more or longer) moves every block after it. The exe reads no
// variable by name (none in its strings), so its runtime gets an empty environment: Windows and the other DLLs still
// see the real one.
wchar_t g_empty_env[2] = {0, 0};
using GetEnvFn = LPWCH(WINAPI*)();
using FreeEnvFn = BOOL(WINAPI*)(LPWCH);
GetEnvFn r_getenv;
FreeEnvFn r_freeenv;
LPWCH WINAPI GetEnv() { return g_empty_env; }
BOOL WINAPI FreeEnv(LPWCH p) { return p == g_empty_env ? TRUE : r_freeenv(p); }

// TXKPC_SKEW=<seconds> (tests): the exe's clocks run that far ahead (QueryPerformanceCounter, GetTickCount,
// timeGetTime, GetSystemTimeAsFileTime) - a load after a long gap, or "back in time" after a reboot, in one sitting.
double g_skew = 0;
using QpcFn = BOOL(WINAPI*)(LARGE_INTEGER*);
using TickFn = DWORD(WINAPI*)();
using FileTimeFn = void(WINAPI*)(LPFILETIME);
QpcFn r_qpc;
TickFn r_tick, r_tgt;
FileTimeFn r_ftime;
BOOL WINAPI SkewQpc(LARGE_INTEGER* c) {
  const BOOL ok = r_qpc(c);
  LARGE_INTEGER f;
  QueryPerformanceFrequency(&f);
  if (ok && c) c->QuadPart += LONGLONG(g_skew * double(f.QuadPart));
  return ok;
}
DWORD WINAPI SkewTick() { return r_tick() + DWORD(g_skew * 1000.0); }
DWORD WINAPI SkewTgt() { return r_tgt() + DWORD(g_skew * 1000.0); }
void WINAPI SkewFileTime(LPFILETIME t) {
  r_ftime(t);
  ULARGE_INTEGER u{{t->dwLowDateTime, t->dwHighDateTime}};
  u.QuadPart += ULONGLONG(g_skew * 1e7);
  t->dwLowDateTime = u.LowPart;
  t->dwHighDateTime = u.HighPart;
}
void InstallSkew() {
  const char* e = std::getenv("TXKPC_SKEW");
  if (!e) return;
  g_skew = std::atof(e);
  bool ok = HookImport("kernel32.dll", "QueryPerformanceCounter", reinterpret_cast<void*>(&SkewQpc), reinterpret_cast<void**>(&r_qpc));
  ok &= HookImport("kernel32.dll", "GetTickCount", reinterpret_cast<void*>(&SkewTick), reinterpret_cast<void**>(&r_tick));
  ok &= HookImport("winmm.dll", "timeGetTime", reinterpret_cast<void*>(&SkewTgt), reinterpret_cast<void**>(&r_tgt));
  ok &= HookImport("kernel32.dll", "GetSystemTimeAsFileTime", reinterpret_cast<void*>(&SkewFileTime), reinterpret_cast<void**>(&r_ftime));
  Log("arena: clocks %+.0f s ahead (%s)\n", g_skew, ok ? "all hooked" : "NOT all hooked");
}

void Install() {
  if (const char* e = std::getenv("TXKPC_TEST_HANDLES")) {   // (test)
    const int n = std::atoi(e);
    for (int i = 0; i < n; ++i) CreateEventW(nullptr, FALSE, FALSE, nullptr);
    Log("arena: test: %d handles made first\n", n);
  }
  if (const char* e = std::getenv("TXKPC_ARENA"); e && std::strcmp(e, "0") == 0) {
    Log("arena: off (TXKPC_ARENA=0)\n");
    return;
  }
  InstallSkew();
  AddVectoredExceptionHandler(1, &CrashLog);
  // At a fixed address (the same in every session: pointers into it mean the same next time), else anywhere.
  g_base = static_cast<BYTE*>(VirtualAlloc(reinterpret_cast<void*>(kFixedBase), kReserve, MEM_RESERVE, PAGE_READWRITE));
  if (!g_base) {
    Log("arena: %08x is taken\n", unsigned(kFixedBase));
    g_base = static_cast<BYTE*>(VirtualAlloc(nullptr, kReserve, MEM_RESERVE, PAGE_READWRITE));
  }
  if (!g_base) { Log("arena: could not reserve %u MB\n", unsigned(kReserve >> 20)); return; }
  VirtualAlloc(g_base, kCommitStep, MEM_COMMIT, PAGE_READWRITE);
  g_st = reinterpret_cast<State*>(g_base);
  std::memset(g_st, 0, sizeof(State));
  g_st->committed = kCommitStep;
  g_st->bump = (sizeof(State) + 15) & ~size_t(15);
  bool ok = HookImport("kernel32.dll", "HeapCreate", reinterpret_cast<void*>(&Create), reinterpret_cast<void**>(&r_create));
  ok &= HookImport("kernel32.dll", "HeapAlloc", reinterpret_cast<void*>(&Alloc), reinterpret_cast<void**>(&r_alloc));
  ok &= HookImport("kernel32.dll", "HeapFree", reinterpret_cast<void*>(&Free), reinterpret_cast<void**>(&r_free));
  ok &= HookImport("kernel32.dll", "HeapReAlloc", reinterpret_cast<void*>(&ReAlloc), reinterpret_cast<void**>(&r_realloc));
  ok &= HookImport("kernel32.dll", "HeapSize", reinterpret_cast<void*>(&Size), reinterpret_cast<void**>(&r_size));
  ok &= HookImport("kernel32.dll", "HeapSetInformation", reinterpret_cast<void*>(&SetInfo), reinterpret_cast<void**>(&r_setinfo));
  if (HookImport("d3d11.dll", "D3D11CreateDevice", reinterpret_cast<void*>(&D3DCreate), reinterpret_cast<void**>(&r_d3dcreate)))
    Log("arena: D3D11CreateDevice hooked\n");
  if (HookImport("fmod.dll", "?release@Sound@FMOD@@QAG?AW4FMOD_RESULT@@XZ", reinterpret_cast<void*>(&SoundRelease),
                 reinterpret_cast<void**>(&r_sound_release)))
    Log("arena: Sound::release held back\n");
  HookImport("fmod.dll", "?createSound@System@FMOD@@QAG?AW4FMOD_RESULT@@PBDIPAUFMOD_CREATESOUNDEXINFO@@PAPAVSound@2@@Z",
             reinterpret_cast<void*>(&CreateSound), reinterpret_cast<void**>(&r_create_sound));
  HookImport("fmod.dll", "?createStream@System@FMOD@@QAG?AW4FMOD_RESULT@@PBDIPAUFMOD_CREATESOUNDEXINFO@@PAPAVSound@2@@Z",
             reinterpret_cast<void*>(&CreateStream), reinterpret_cast<void**>(&r_create_stream));
  HookImport("fmod.dll", "?playSound@System@FMOD@@QAG?AW4FMOD_RESULT@@PAVSound@2@PAVChannelGroup@2@_NPAPAVChannel@2@@Z",
             reinterpret_cast<void*>(&PlaySoundHook), reinterpret_cast<void**>(&r_play_sound));
  if (g_sndlog) {
    HookImport("fmod.dll", "?setPaused@ChannelControl@FMOD@@QAG?AW4FMOD_RESULT@@_N@Z",
               reinterpret_cast<void*>(&SetPausedHook), reinterpret_cast<void**>(&r_set_paused));
    HookImport("fmod.dll", "?setVolume@ChannelControl@FMOD@@QAG?AW4FMOD_RESULT@@M@Z",
               reinterpret_cast<void*>(&SetVolumeHook), reinterpret_cast<void**>(&r_set_volume));
    HookImport("fmod.dll", "?setMode@Channel@FMOD@@QAG?AW4FMOD_RESULT@@I@Z",
               reinterpret_cast<void*>(&ChSetModeHook), reinterpret_cast<void**>(&r_ch_set_mode));
    HookImport("fmod.dll", "?setMode@Sound@FMOD@@QAG?AW4FMOD_RESULT@@I@Z",
               reinterpret_cast<void*>(&SndSetModeHook), reinterpret_cast<void**>(&r_snd_set_mode));
    Log("arena: sound log on\n");
  }
  if (HookImport("kernel32.dll", "GetEnvironmentStringsW", reinterpret_cast<void*>(&GetEnv), reinterpret_cast<void**>(&r_getenv)) &&
      HookImport("kernel32.dll", "FreeEnvironmentStringsW", reinterpret_cast<void*>(&FreeEnv), reinterpret_cast<void**>(&r_freeenv)))
    Log("arena: the game's runtime gets an empty environment\n");
  else
    ok = false;
  Log("arena: command line: %s\n", GetCommandLineA());
  g_on = ok;
  Log("arena: %s, %u MB reserved at %p\n", ok ? "on" : "NOT all hooked", unsigned(kReserve >> 20), g_base);
}

// ---- save states (prototype: in memory) ----
struct Snapshot {
  std::vector<BYTE> heap;   // [base, bump)
  std::vector<BYTE> data;   // the exe's .data (incl. its uninitialised part)
  bool valid = false;
};
Snapshot g_snap;

BYTE* DataSection(size_t* size) {
  auto* base = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
  auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
  auto* sec = IMAGE_FIRST_SECTION(nt);
  for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i)
    if (std::memcmp(sec[i].Name, ".data", 6) == 0) {
      *size = sec[i].Misc.VirtualSize;
      return base + sec[i].VirtualAddress;
    }
  return nullptr;
}

bool Save() {
  if (!g_on) return false;
  size_t dn = 0;
  BYTE* d = DataSection(&dn);
  if (!d) return false;
  AcquireSRWLockExclusive(&g_lock);
  g_snap.heap.assign(g_base, g_base + g_st->bump);
  g_snap.data.assign(d, d + dn);
  g_snap.valid = true;
  ReleaseSRWLockExclusive(&g_lock);
  Log("arena: saved %u KB heap + %u KB data (%llu allocs, %llu frees so far)\n", unsigned(g_snap.heap.size() >> 10),
      unsigned(dn >> 10), (unsigned long long)g_st->allocs, (unsigned long long)g_st->frees);
  return true;
}
// TXKPC_DUMP=<present>:<file> (research): the heap range and .data as they are, with a small header.
void DumpTo(const char* file) {
  size_t dn = 0;
  BYTE* d = DataSection(&dn);
  FILE* f = std::fopen(file, "wb");
  if (!f || !d) return;
  AcquireSRWLockExclusive(&g_lock);
  const uint32_t hdr[6] = {0x504d5544, uint32_t(uintptr_t(g_base)), uint32_t(g_st->bump), uint32_t(uintptr_t(d)),
                           uint32_t(dn), uint32_t(g_st->allocs)};
  std::fwrite(hdr, sizeof(hdr), 1, f);
  std::fwrite(g_base, 1, g_st->bump, f);
  std::fwrite(d, 1, dn, f);
  ReleaseSRWLockExclusive(&g_lock);
  std::fclose(f);
  Log("arena: dumped to %s (bump %u, allocs %u)\n", file, hdr[2], hdr[5]);
}
void DumpTick(uint64_t presents) {
  static const char* spec = std::getenv("TXKPC_DUMP");
  if (!spec || !g_on) return;
  if (std::strtoull(spec, nullptr, 10) == presents) DumpTo(std::strchr(spec, ':') + 1);
}

bool Load() {
  if (!g_on || !g_snap.valid) return false;
  size_t dn = 0;
  BYTE* d = DataSection(&dn);
  if (!d || dn != g_snap.data.size()) return false;
  AcquireSRWLockExclusive(&g_lock);
  const size_t committed = g_st->committed;
  if (!CommitTo(g_snap.heap.size())) { ReleaseSRWLockExclusive(&g_lock); return false; }
  std::memcpy(g_base, g_snap.heap.data(), g_snap.heap.size());
  g_st->committed = std::max(committed, g_st->committed);   // (pages stay committed: the saved count may be lower)
  std::memcpy(d, g_snap.data.data(), dn);
  ReleaseSRWLockExclusive(&g_lock);
  Log("arena: loaded %u KB heap + %u KB data\n", unsigned(g_snap.heap.size() >> 10), unsigned(dn >> 10));
  return true;
}

// ---- across sessions (research) ----
// Baseline: the heap and .data at the first Present of every session (start-up is repeatable: the same allocations
// at the same places; what differs between sessions is the exe's place (ASLR), per-process encoded values and the
// session's objects / handles). A state file holds the state, its session's baseline, the exe's place then and the
// live buffers (description + contents). Loading in another session, word by word: unchanged since that baseline ->
// this session's baseline word; changed -> the saved word with exe pointers moved, the saved buffers' pointers swapped
// for new ones made from them, and other values that were session pointers at the baseline (old baseline value ->
// this baseline's value at the same place) swapped.
struct Image { std::vector<uint32_t> heap, data; uintptr_t exe = 0; };
Image g_baseline;

void TakeBaseline() {
  if (!g_on || !g_baseline.heap.empty()) return;
  size_t dn = 0;
  BYTE* d = DataSection(&dn);
  AcquireSRWLockExclusive(&g_lock);
  const uint32_t* h = reinterpret_cast<const uint32_t*>(g_base);
  g_baseline.heap.assign(h, h + g_st->bump / 4);
  ReleaseSRWLockExclusive(&g_lock);
  const uint32_t* dd = reinterpret_cast<const uint32_t*>(d);
  g_baseline.data.assign(dd, dd + dn / 4);
  g_baseline.exe = ExeBase();
  Log("arena: baseline taken: %u KB heap, %u allocs, exe at %08x\n", unsigned(g_baseline.heap.size() / 256),
      unsigned(g_st->allocs), unsigned(g_baseline.exe));
}

// A state file: this header, then one deflate stream (miniz, level 1: ~0.5 s, 214 MB -> ~25 MB): the heap, .data,
// the start-up baseline's heap and .data, the baseline's exe place, the buffers (old pointer, description, contents),
// the render target views, the session's objects in creation order (kind, pointer, name).
struct FileHeader {
  uint32_t magic = 0x534b5854, version = 3;
  uint32_t exe, exe_size, arena;
  uint32_t heap_words, data_words, base_heap_words, base_data_words, nbufs, nrtvs;
};

// Research side file: the session's objects and its memory map (each region: base, size, allocation base, type, module).
void WriteMap(const char* path) {
  FILE* f = std::fopen(path, "w");
  if (!f) return;
  std::fprintf(f, "exe %08x arena %08x\n", unsigned(ExeBase()), unsigned(uintptr_t(g_base)));
  {   // the process's heaps: handle = the heap's first segment
    HANDLE hs[256];
    const DWORD nh = GetProcessHeaps(256, hs);
    for (DWORD i = 0; i < nh && i < 256; ++i)
      std::fprintf(f, "heap %08x%s\n", unsigned(uintptr_t(hs[i])), hs[i] == GetProcessHeap() ? " process" : "");
    // which module made each heap is not known; the CRT heaps of modules are found by their _crtheap-like globals:
    // a module's data section holding a heap handle
    for (DWORD i = 0; i < nh && i < 256; ++i) {
      MEMORY_BASIC_INFORMATION mi{};
      for (uintptr_t a = 0x10000; a < 0x80000000; a = uintptr_t(mi.BaseAddress) + mi.RegionSize) {
        if (!VirtualQuery(reinterpret_cast<void*>(a), &mi, sizeof(mi))) break;
        if (mi.Type != MEM_IMAGE || mi.State != MEM_COMMIT || mi.Protect != PAGE_READWRITE) continue;
        const uint32_t* w = static_cast<const uint32_t*>(mi.BaseAddress);
        for (size_t k = 0; k < mi.RegionSize / 4; ++k)
          if (w[k] == uint32_t(uintptr_t(hs[i]))) {
            HMODULE h = nullptr;
            char full[MAX_PATH] = "?";
            if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                   reinterpret_cast<LPCSTR>(&w[k]), &h))
              GetModuleFileNameA(h, full, MAX_PATH);
            const char* b = std::strrchr(full, '\\');
            std::fprintf(f, "heapref %08x %s\n", unsigned(uintptr_t(hs[i])), b ? b + 1 : full);
          }
      }
    }
  }
  AcquireSRWLockExclusive(&g_obj_lock);
  for (size_t i = 0; i < g_objs.size(); ++i)
    std::fprintf(f, "obj %zu %d %08x %s\n", i, g_objs[i].kind, g_objs[i].ptr, g_objs[i].name.c_str());
  ReleaseSRWLockExclusive(&g_obj_lock);
  for (uintptr_t a = 0x10000; a < 0x80000000;) {
    MEMORY_BASIC_INFORMATION mi{};
    if (!VirtualQuery(reinterpret_cast<void*>(a), &mi, sizeof(mi))) break;
    if (mi.State == MEM_COMMIT) {
      char mod[MAX_PATH] = "-";
      if (mi.Type == MEM_IMAGE) {
        HMODULE h = nullptr;
        if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               static_cast<LPCSTR>(mi.BaseAddress), &h)) {
          char full[MAX_PATH];
          if (GetModuleFileNameA(h, full, MAX_PATH)) {
            const char* b = std::strrchr(full, '\\');
            std::snprintf(mod, sizeof(mod), "%s", b ? b + 1 : full);
          }
        }
      }
      std::fprintf(f, "reg %08x %08x %08x %s %x %s\n", unsigned(uintptr_t(mi.BaseAddress)), unsigned(mi.RegionSize),
                   unsigned(uintptr_t(mi.AllocationBase)),
                   mi.Type == MEM_IMAGE ? "img" : mi.Type == MEM_MAPPED ? "map" : "prv", unsigned(mi.Protect), mod);
    }
    a = uintptr_t(mi.BaseAddress) + mi.RegionSize;
  }
  std::fclose(f);
}

// Deflate into a file, a piece at a time (no copy of the whole state: the 32-bit game has ~1 GB of address space).
struct ZOut {
  FILE* f;
  mz_stream z{};
  std::vector<unsigned char> buf = std::vector<unsigned char>(1 << 20);
  bool ok;
  explicit ZOut(FILE* file) : f(file) { ok = mz_deflateInit(&z, 1) == MZ_OK; }
  ~ZOut() { mz_deflateEnd(&z); }
  void Put(const void* p, size_t n, bool finish = false) {
    z.next_in = static_cast<const unsigned char*>(p);
    z.avail_in = static_cast<mz_uint32>(n);
    while (ok) {
      z.next_out = buf.data();
      z.avail_out = static_cast<mz_uint32>(buf.size());
      const int r = mz_deflate(&z, finish ? MZ_FINISH : MZ_NO_FLUSH);
      const size_t got = buf.size() - z.avail_out;
      if (got && std::fwrite(buf.data(), 1, got, f) != got) ok = false;
      if (r == MZ_STREAM_END) break;
      if (r != MZ_OK && r != MZ_BUF_ERROR) { ok = false; break; }
      if (!finish && z.avail_in == 0 && z.avail_out != 0) break;
    }
  }
  bool Finish() { Put(nullptr, 0, true); return ok; }
};
struct ZIn {
  FILE* f;
  mz_stream z{};
  std::vector<unsigned char> buf = std::vector<unsigned char>(1 << 20);
  bool ok;
  explicit ZIn(FILE* file) : f(file) { ok = mz_inflateInit(&z) == MZ_OK; }
  ~ZIn() { mz_inflateEnd(&z); }
  bool Get(void* p, size_t n) {
    z.next_out = static_cast<unsigned char*>(p);
    z.avail_out = static_cast<mz_uint32>(n);
    while (ok && z.avail_out) {
      if (!z.avail_in) {   // (at the file's end miniz may still hold output: inflate is called with no input then)
        const size_t got = std::fread(buf.data(), 1, buf.size(), f);
        z.next_in = buf.data();
        z.avail_in = static_cast<mz_uint32>(got);
      }
      const int r = mz_inflate(&z, MZ_NO_FLUSH);
      if (r == MZ_STREAM_END) { if (z.avail_out) ok = false; break; }
      if (r != MZ_OK) { ok = false; break; }
    }
    return ok;
  }
};

bool SaveFile(const char* path) {
  g_why.clear();
  if (!g_on || g_baseline.heap.empty() || !g_device) { g_why = "Save states are off"; return false; }
  const uint64_t t_start = GetTickCount64();
  size_t dn = 0;
  BYTE* d = DataSection(&dn);
  const std::string tmp = std::string(path) + ".tmp";
  FILE* f = std::fopen(tmp.c_str(), "wb");
  if (!f) { g_why = "Cannot write the state file"; return false; }
  ZOut z(f);
  // the live buffers' contents
  ID3D11DeviceContext* ctx = nullptr;
  g_device->GetImmediateContext(&ctx);
  std::vector<std::pair<ID3D11Buffer*, D3D11_BUFFER_DESC>> live;
  AcquireSRWLockExclusive(&g_buf_lock);
  for (auto& [b, lb] : g_bufs) live.push_back({b, lb.desc});
  ReleaseSRWLockExclusive(&g_buf_lock);
  AcquireSRWLockExclusive(&g_lock);
  FileHeader fh;
  fh.exe = uint32_t(ExeBase());
  fh.exe_size = uint32_t(ExeSize());
  fh.arena = uint32_t(uintptr_t(g_base));
  fh.heap_words = uint32_t(g_st->bump / 4);
  fh.data_words = uint32_t(dn / 4);
  fh.base_heap_words = uint32_t(g_baseline.heap.size());
  fh.base_data_words = uint32_t(g_baseline.data.size());
  fh.nbufs = uint32_t(live.size());
  std::vector<std::pair<ID3D11RenderTargetView*, LiveRtv>> rtvs;
  AcquireSRWLockExclusive(&g_buf_lock);
  for (auto& [v, lr] : g_rtvs) rtvs.push_back({v, lr});
  ReleaseSRWLockExclusive(&g_buf_lock);
  fh.nrtvs = uint32_t(rtvs.size());
  std::fwrite(&fh, sizeof(fh), 1, f);
  z.Put(g_base, size_t(fh.heap_words) * 4);
  z.Put(d, size_t(fh.data_words) * 4);
  ReleaseSRWLockExclusive(&g_lock);
  z.Put(g_baseline.heap.data(), g_baseline.heap.size() * 4);
  z.Put(g_baseline.data.data(), g_baseline.data.size() * 4);
  z.Put(&g_baseline.exe, 4);
  for (auto& [b, desc] : live) {
    D3D11_BUFFER_DESC sd = desc;
    sd.Usage = D3D11_USAGE_STAGING;
    sd.BindFlags = 0;
    sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    sd.MiscFlags = 0;
    ID3D11Buffer* st = nullptr;
    std::vector<BYTE> bytes(desc.ByteWidth);
    if (SUCCEEDED(r_cbuf(g_device, &sd, nullptr, &st))) {
      ctx->CopyResource(st, b);
      D3D11_MAPPED_SUBRESOURCE m;
      if (SUCCEEDED(ctx->Map(st, 0, D3D11_MAP_READ, 0, &m))) {
        std::memcpy(bytes.data(), m.pData, desc.ByteWidth);
        ctx->Unmap(st, 0);
      }
      st->Release();
    }
    const uint32_t old = uint32_t(uintptr_t(b));
    z.Put(&old, 4);
    z.Put(&desc, sizeof(desc));
    z.Put(bytes.data(), bytes.size());
  }
  for (auto& [v, lr] : rtvs) {
    const uint32_t ov = uint32_t(uintptr_t(v)), orr = uint32_t(uintptr_t(lr.res)), hd = lr.has_desc;
    z.Put(&ov, 4);
    z.Put(&orr, 4);
    z.Put(&hd, 4);
    z.Put(&lr.desc, sizeof(lr.desc));
  }
  ctx->Release();
  {   // the session's objects, in creation order
    AcquireSRWLockExclusive(&g_obj_lock);
    const std::vector<Obj> objs = g_objs;
    ReleaseSRWLockExclusive(&g_obj_lock);
    const uint32_t n = uint32_t(objs.size());
    z.Put(&n, 4);
    for (const Obj& o : objs) {
      const int32_t kind = o.kind;
      const uint32_t ptr = o.ptr, len = uint32_t(o.name.size());
      z.Put(&kind, 4);
      z.Put(&ptr, 4);
      z.Put(&len, 4);
      z.Put(o.name.data(), len);
    }
  }
  {   // the music (optional at load: older states end above)
    const MusicRec mr = CurrentMusic();
    z.Put(&mr, sizeof(mr));
    Log("arena: music: %s channel %08x stream %08x at %u ms, volume %.2f%s\n", mr.playing ? "playing" : "none", mr.ch,
        mr.snd, mr.pos_ms, mr.vol, mr.paused ? ", paused" : "");
  }
  {   // the recipes (optional at load: older states end above)
    AcquireSRWLockExclusive(&g_obj_lock);
    const auto recipes = g_recipes;
    ReleaseSRWLockExclusive(&g_obj_lock);
    const uint32_t magic = kRecipeMagic, n = uint32_t(recipes.size());
    z.Put(&magic, 4);
    z.Put(&n, 4);
    for (const auto& [ptr, kr] : recipes) {
      const int32_t kind = kr.first;
      const uint32_t len = uint32_t(kr.second.size());
      z.Put(&ptr, 4);
      z.Put(&kind, 4);
      z.Put(&len, 4);
      z.Put(kr.second.data(), len);
    }
  }
  const bool ok = z.Finish();
  const long bytes = std::ftell(f);
  const bool closed = std::fclose(f) == 0;
  if (!ok || !closed || !MoveFileExA(tmp.c_str(), path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    DeleteFileA(tmp.c_str());
    g_why = "Cannot write the state file";
    Log("arena: state file %s: writing failed\n", path);
    return false;
  }
  if (std::getenv("TXKPC_MAPFILE")) {   // (research)
    WriteMap((std::string(path) + ".map.txt").c_str());
    LogOtherHeaps();
  }
  Log("arena: state file %s: %u KB heap, %u buffers, %ld KB on disk, %llu ms\n", path, unsigned(fh.heap_words / 256),
      fh.nbufs, bytes >> 10, (unsigned long long)(GetTickCount64() - t_start));
  return true;
}

bool LoadFile(const char* path) {
  g_why.clear();
  if (!g_on || g_baseline.heap.empty() || !g_device) { g_why = "Save states are off"; return false; }
  const uint64_t t_start = GetTickCount64();
  FILE* f = std::fopen(path, "rb");
  if (!f) { g_why = "This slot is empty"; return false; }
  FileHeader fh;
  bool ok = std::fread(&fh, sizeof(fh), 1, f) == 1 && fh.magic == FileHeader{}.magic && fh.version == 3 &&
            fh.arena == uint32_t(uintptr_t(g_base));
  if (!ok) {
    Log("arena: %s: refused - not a state file of this version\n", path);
    g_why = "This state is from another version";
    std::fclose(f);
    return false;
  }
  ZIn z(f);
  size_t dn = 0;
  BYTE* d = DataSection(&dn);
  ok = ok && fh.data_words == dn / 4 && fh.exe_size == ExeSize();
  if (ok && fh.exe != uint32_t(ExeBase())) {   // (see RelaunchFixed: pointers into the exe can't be told from data)
    Log("arena: %s: refused - saved with the exe at %08x, now at %08x\n", path, fh.exe, unsigned(ExeBase()));
    g_why = "This state can't be loaded here";
    std::fclose(f);
    return false;
  }
  std::vector<uint32_t> S(ok ? fh.heap_words : 0), SD(ok ? fh.data_words : 0), BA(ok ? fh.base_heap_words : 0),
      BAD(ok ? fh.base_data_words : 0);
  uint32_t base_exe = 0;
  ok = ok && z.Get(S.data(), S.size() * 4) && z.Get(SD.data(), SD.size() * 4) && z.Get(BA.data(), BA.size() * 4) &&
       z.Get(BAD.data(), BAD.size() * 4) && z.Get(&base_exe, 4);
  // The two sessions' start-ups must have laid the heap out alike (the game's stack and registers hold this session's
  // addresses when the load returns to it): every block at the same place with the same class and size.
  // The baseline is taken at the first Present while a worker thread may still be allocating (2026-12-07: the owner's
  // state had 6 blocks fewer than a new session - the same 7832-byte objects, made just after the saving session's
  // baseline). So the two chains are compared as far as both go; the longer one's extra blocks must be in the other
  // session's later heap too, at the same places (this session's start-up longer: in the saved heap; the saved one
  // longer: in this session's heap now).
  if (ok) {
    const std::vector<uint32_t>& NB = g_baseline.heap;
    const bool ours_longer = NB.size() > BA.size();
    const std::vector<uint32_t>& L = ours_longer ? NB : BA;   // the longer start-up
    const uint32_t* later = ours_longer ? S.data() : reinterpret_cast<const uint32_t*>(g_base);
    const size_t later_n = ours_longer ? S.size() : g_st->bump / 4;
    const size_t common = std::min(BA.size(), NB.size());
    size_t blocks = 0, extra = 0, bad_at = 0;
    bool same = true;
    for (size_t o = ((sizeof(State) + 15) & ~size_t(15)) / 4; o + 4 <= L.size();) {
      const uint32_t cls = L[o], size = L[o + 1], magic = L[o + 2];
      const bool in_both = o + 4 <= common;
      const uint32_t* other = in_both ? (ours_longer ? BA.data() : NB.data()) + o
                                      : (o + 4 <= later_n ? later + o : nullptr);
      if (!other || cls != other[0] || size != other[1] || magic != other[2] ||
          (magic != kMagicUsed && magic != kMagicFree) || cls >= kClasses) {
        same = false;
        bad_at = o * 4;
        break;
      }
      ++(in_both ? blocks : extra);
      o += (16 + ClassSize(int(cls))) / 4;
    }
    if (!same) {
      Log("arena: %s: refused - this session's start-up laid the heap out differently (sizes %zu / %zu words, first "
          "difference at +%zx after %zu blocks)\n", path, BA.size(), NB.size(), bad_at, blocks + extra);
      g_why = "This state can't be loaded here";
      std::fclose(f);
      return false;
    }
    Log("arena: start-up layouts alike (%zu blocks; %zu more in %s, made later in the other)\n", blocks, extra,
        ours_longer ? "this session's" : "the saved one's");
  }
  // the saved buffers, made again
  g_loading = true;
  struct LoadingOff { ~LoadingOff() { g_loading = false; } } loading_off;
  std::map<uint32_t, uint32_t> bufmap;
  for (uint32_t i = 0; ok && i < fh.nbufs; ++i) {
    uint32_t old = 0;
    D3D11_BUFFER_DESC desc;
    ok = z.Get(&old, 4) && z.Get(&desc, sizeof(desc));
    std::vector<BYTE> bytes(ok ? desc.ByteWidth : 0);
    ok = ok && z.Get(bytes.data(), bytes.size());
    if (!ok) break;
    D3D11_SUBRESOURCE_DATA init{bytes.data(), 0, 0};
    ID3D11Buffer* nb = nullptr;
    if (SUCCEEDED(g_device->CreateBuffer(&desc, &init, &nb))) bufmap[old] = uint32_t(uintptr_t(nb));
  }
  struct SavedRtv { uint32_t view, res, has_desc; D3D11_RENDER_TARGET_VIEW_DESC desc; };
  std::vector<SavedRtv> saved_rtvs(ok ? fh.nrtvs : 0);
  for (SavedRtv& r : saved_rtvs)
    ok = ok && z.Get(&r.view, 4) && z.Get(&r.res, 4) && z.Get(&r.has_desc, 4) && z.Get(&r.desc, sizeof(r.desc));
  std::vector<Obj> old_objs;
  uint32_t n_objs = 0;
  ok = ok && z.Get(&n_objs, 4) && n_objs < 1000000;
  for (uint32_t i = 0; ok && i < n_objs; ++i) {
    int32_t kind = 0;
    uint32_t ptr = 0, len = 0;
    ok = z.Get(&kind, 4) && z.Get(&ptr, 4) && z.Get(&len, 4) && len < 4096;
    std::string name(ok ? len : 0, '\0');
    ok = ok && z.Get(name.data(), len);
    if (ok) old_objs.push_back({kind, ptr, std::move(name)});
  }
  MusicRec music{};
  const bool have_music = ok && z.Get(&music, sizeof(music)) && music.magic == MusicRec{}.magic;
  std::unordered_map<uint32_t, std::pair<int, std::string>> old_recipes;   // (states from 2026-12-07 on)
  if (have_music) {
    uint32_t magic = 0, n = 0;
    if (z.Get(&magic, 4) && magic == kRecipeMagic && z.Get(&n, 4) && n < 100000)
      for (uint32_t i = 0; i < n; ++i) {
        uint32_t ptr = 0, len = 0;
        int32_t kind = 0;
        if (!z.Get(&ptr, 4) || !z.Get(&kind, 4) || !z.Get(&len, 4) || len > (64u << 20)) { ok = false; break; }
        std::string r(len, '\0');
        if (!z.Get(r.data(), len)) { ok = false; break; }
        old_recipes[ptr] = {kind, std::move(r)};
      }
  }
  std::fclose(f);
  if (!ok) {
    Log("arena: state file %s unusable\n", path);
    g_why = "This state file is damaged";
    for (auto& [o, n] : bufmap) reinterpret_cast<ID3D11Buffer*>(uintptr_t(n))->Release();
    return false;
  }
  const std::vector<uint32_t>& BB = g_baseline.heap;
  const std::vector<uint32_t>& BBD = g_baseline.data;
  const uint32_t exe_lo = fh.exe, exe_hi = fh.exe + fh.exe_size, delta = uint32_t(ExeBase()) - fh.exe;
  const uint32_t base_exe_lo = base_exe, base_exe_hi = base_exe + fh.exe_size;
  const uint32_t ar_lo = fh.arena, ar_hi = fh.arena + uint32_t(kReserve);
  // v2. Heap: as saved (the start-ups don't lay it out the same, so baselines can't be mixed there); only the known
  // outside objects are swapped: D3D objects and FMOD sounds by kind + creation index (the same order every session:
  // measured), streams by name, the buffers made again above, exe pointers moved. .data: as saved, except words that
  // differed between the two start-ups and haven't changed since (the security cookie, encoded pointers, handles):
  // those keep this session's value.
  std::unordered_map<uint32_t, uint32_t> objmap;
  size_t n_obj_old = 0, n_obj_missing = 0;
  {
    const std::vector<Obj>& old = old_objs;
    n_obj_old = old.size();
    AcquireSRWLockExclusive(&g_obj_lock);
    const std::vector<Obj> now = g_objs;
    ReleaseSRWLockExclusive(&g_obj_lock);
    std::map<int, std::vector<uint32_t>> now_by_kind;
    for (const Obj& o : now)
      if (o.kind != 3) now_by_kind[o.kind].push_back(o.ptr);
    std::map<int, size_t> seen;
    std::map<std::pair<int, std::string>, uint32_t> by_recipe;   // this session's objects by recipe
    {
      AcquireSRWLockExclusive(&g_obj_lock);
      for (const auto& [ptr, kr] : g_recipes) by_recipe.emplace(kr, ptr);
      ReleaseSRWLockExclusive(&g_obj_lock);
    }
    size_t n_recipe_same = 0, n_recipe_made = 0;
    for (const Obj& o : old) {
      if (o.kind == 3) continue;   // buffers: made again from the file
      const size_t k = seen[o.kind]++;
      if (auto rit = old_recipes.find(o.ptr); rit != old_recipes.end() && rit->second.first == o.kind) {
        if (objmap.count(o.ptr)) continue;   // (state objects: the same pointer for the same description)
        if (auto it = by_recipe.find(rit->second); it != by_recipe.end()) {
          objmap[o.ptr] = it->second;
          ++n_recipe_same;
        } else if (void* made = MakeFromRecipe(g_device, o.kind, rit->second.second)) {
          objmap[o.ptr] = uint32_t(uintptr_t(made));
          by_recipe.emplace(rit->second, uint32_t(uintptr_t(made)));
          ++n_recipe_made;
        } else {
          ++n_obj_missing;
          Log("arena: object kind %d #%zu (%08x) could not be made from its recipe\n", o.kind, k, o.ptr);
        }
        continue;
      }
      if (o.kind == 202) {         // a stream: this session's of that name, else a new one
        uint32_t found = 0;
        for (const Obj& n : now)
          if (n.kind == 202 && n.name == o.name) found = n.ptr;
        void* snd = nullptr;
        if (!found && r_create_stream && o.name != "(memory)" &&
            r_create_stream(reinterpret_cast<void*>(uintptr_t(now_by_kind[200].empty() ? 0 : now_by_kind[200][0])),
                            o.name.c_str(), 0x0a /* as the game: FMOD_LOOP_NORMAL | FMOD_2D */, nullptr, &snd) == 0) {
          found = uint32_t(uintptr_t(snd));
          g_streams.insert(snd);
        }
        if (found) objmap[o.ptr] = found; else ++n_obj_missing;
        continue;
      }
      if (o.kind == 9) continue;   // render target views: made again below
      auto& v = now_by_kind[o.kind];
      if (k < v.size()) objmap[o.ptr] = v[k];
      else { ++n_obj_missing; Log("arena: no counterpart for object kind %d #%zu (%08x)\n", o.kind, k, o.ptr); }
    }
    if (!old_recipes.empty())
      Log("arena: recipes: %zu saved, %zu objects found in this session, %zu made\n", old_recipes.size(),
          n_recipe_same, n_recipe_made);
  }
  if (have_music && Fm().ok()) {
    const FmodCalls& fm = Fm();
    for (void* c : g_music_ch) fm.set_paused(c, true);   // this session's: nothing in the state points at them
    std::string how = "none saved";
    if (music.playing) {
      auto it = objmap.find(music.snd);
      void* ch = nullptr;
      void* sys = reinterpret_cast<void*>(uintptr_t(g_objs.empty() ? 0 : [&] {
        for (const Obj& o : g_objs) if (o.kind == 200) return o.ptr;
        return 0u;
      }()));
      if (it == objmap.end()) how = "its stream not found";
      else if (!sys || fm.play(sys, reinterpret_cast<void*>(uintptr_t(it->second)), nullptr, true, &ch) != 0 || !ch)
        how = "could not play it";
      else {
        fm.set_position(ch, music.pos_ms, 1 /* FMOD_TIMEUNIT_MS */);
        fm.set_volume(ch, music.vol);
        fm.set_paused(ch, music.paused != 0);
        g_music_ch.insert(ch);
        g_cur_ch = ch;
        objmap[music.ch] = uint32_t(uintptr_t(ch));
        char b[96];
        std::snprintf(b, sizeof(b), "channel %08x -> %p at %u ms", music.ch, ch, music.pos_ms);
        how = b;
      }
    }
    Log("arena: music: %zu channels of this session paused; saved music: %s\n", g_music_ch.size(), how.c_str());
  }
  size_t n_rtv = 0;
  for (const SavedRtv& r : saved_rtvs) {
    auto it = objmap.find(r.res);
    ID3D11RenderTargetView* nv = nullptr;
    if (it != objmap.end() &&
        SUCCEEDED(g_device->CreateRenderTargetView(reinterpret_cast<ID3D11Resource*>(uintptr_t(it->second)),
                                                   r.has_desc ? &r.desc : nullptr, &nv))) {
      objmap[r.view] = uint32_t(uintptr_t(nv));
      ++n_rtv;
    } else {
      Log("arena: render target view %08x on %08x: no counterpart\n", r.view, r.res);
      ++n_obj_missing;
    }
  }
  Log("arena: %zu of %zu render target views made again\n", n_rtv, saved_rtvs.size());
  size_t n_base = 0, n_exe = 0, n_buf = 0, n_map = 0;
  auto fix = [&](uint32_t v) -> uint32_t {
    if (v >= exe_lo && v < exe_hi) { if (delta) ++n_exe; return v + delta; }
    if (auto it = bufmap.find(v); it != bufmap.end()) { ++n_buf; return it->second; }
    if (auto it = objmap.find(v); it != objmap.end()) { ++n_map; return it->second; }
    return v;
  };
  // Heap words that differ between the two start-ups and haven't changed since keep this session's value, as in .data:
  // the layouts are the same (checked above), so such a word is a per-session value - a kernel handle above all (the
  // game's loader thread record: thread + semaphore handles; a load with the saving session's handles hung the game at
  // quit, 2026-12-04: it waited on another object).
  size_t n_heap_base = 0;
  {
    const std::vector<uint32_t>& NB = g_baseline.heap;
    const bool rule = !std::getenv("TXKPC_TEST_NO_HEAP_RULE");   // (test: the load as before the rule)
    // (Objects the load makes again or maps - buffers, views, D3D / FMOD objects - go through fix(): this session's
    // start-up objects may be gone by now, e.g. buffers released since.)
    for (size_t i = 0; i < S.size(); ++i) {
      const uint32_t v = S[i], f = fix(v);
      if (f == v && rule && i < BA.size() && i < NB.size() && BA[i] != NB[i] && v == BA[i]) {
        S[i] = NB[i];
        ++n_heap_base;
      }
      else S[i] = f;
    }
  }
  for (size_t i = 0; i < SD.size(); ++i) {
    if (i < BAD.size() && i < BBD.size() && BAD[i] != BBD[i] && SD[i] == BAD[i]) { SD[i] = BBD[i]; ++n_base; }
    else SD[i] = fix(SD[i]);
  }
  const size_t conflicts = n_obj_missing, map_size = objmap.size();
  (void)base_exe_lo; (void)base_exe_hi; (void)ar_lo; (void)ar_hi; (void)BA; (void)BB; (void)n_obj_old;
  AcquireSRWLockExclusive(&g_lock);
  const size_t committed = g_st->committed;
  if (!CommitTo(S.size() * 4)) { ReleaseSRWLockExclusive(&g_lock); g_why = "Not enough memory to load"; return false; }
  const size_t now_committed = g_st->committed;
  std::memcpy(g_base, S.data(), S.size() * 4);
  g_st->committed = std::max(committed, now_committed);
  std::memcpy(d, SD.data(), SD.size() * 4);
  ReleaseSRWLockExclusive(&g_lock);
  Log("arena: loaded %s (v3, %llu ms): exe %08x -> %08x; %zu objects mapped (%zu missing); words: %zu .data kept from "
      "this session, %zu heap, %zu exe, %zu buffers (%zu made), %zu objects\n", path,
      (unsigned long long)(GetTickCount64() - t_start), fh.exe, unsigned(ExeBase()), map_size, conflicts, n_base, n_heap_base, n_exe,
      n_buf, bufmap.size(), n_map);
  return true;
}

}  // namespace arena
