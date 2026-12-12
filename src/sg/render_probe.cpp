// Passive D3D9 draw-state capture for identifying Space Giraffe's stereo insertion point.
// No shaders, constants, render targets or game executable bytes are changed by the probe.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "render_probe.h"
#include "stereo_renderer.h"
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace sgprobe {
namespace {
FILE* output = nullptr;
FILE* projections_output = nullptr;
Logger log = nullptr;
std::wstring directory;
unsigned frame = 0, draw = 0, shaders = 0;
unsigned frame_limit = 1200;
bool auto_close = false;
HWND window = nullptr;
std::set<std::string> seen;
std::set<uint32_t> projections_seen;
using DP = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, D3DPRIMITIVETYPE, UINT, UINT);
using DIP = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, D3DPRIMITIVETYPE, INT, UINT, UINT, UINT, UINT);
using DPUP = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, D3DPRIMITIVETYPE, UINT, const void*, UINT);
using DIPUP = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, D3DPRIMITIVETYPE, UINT, UINT, UINT, const void*,
                                          D3DFORMAT, const void*, UINT);
DP original_dp = nullptr;
DIP original_dip = nullptr;
DPUP original_dpup = nullptr;
DIPUP original_dipup = nullptr;

struct ShaderBuffer : IUnknown {
  virtual void* STDMETHODCALLTYPE GetBufferPointer() = 0;
  virtual DWORD STDMETHODCALLTYPE GetBufferSize() = 0;
};
uint32_t Hash(const void* data, size_t count) {
  uint32_t h = 2166136261u;
  const auto* p = static_cast<const unsigned char*>(data);
  for (size_t i = 0; i < count; ++i) h = (h ^ p[i]) * 16777619u;
  return h;
}
template <class Shader>
uint32_t SaveShader(Shader* shader, const wchar_t* prefix) {
  if (!shader) return 0;
  UINT size = 0;
  if (FAILED(shader->GetFunction(nullptr, &size)) || size > 1048576) return 0;
  std::vector<DWORD> words((size + 3) / 4);
  if (FAILED(shader->GetFunction(words.data(), &size))) return 0;
  const uint32_t hash = Hash(words.data(), size);
  wchar_t suffix[64];
  swprintf_s(suffix, L"\\%s-%08x.bin", prefix, hash);
  const auto path = directory + suffix;
  if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) return hash;
  if (FILE* f = _wfopen(path.c_str(), L"wb")) {
    std::fwrite(words.data(), 1, size, f);
    std::fclose(f);
  }
  HMODULE d3dx = GetModuleHandleW(L"d3dx9_40.dll");
  using Disassemble = HRESULT(WINAPI*)(const DWORD*, BOOL, const char*, ShaderBuffer**);
  auto disassemble =
      d3dx ? reinterpret_cast<Disassemble>(GetProcAddress(d3dx, "D3DXDisassembleShader")) : nullptr;
  ShaderBuffer* text = nullptr;
  if (disassemble && SUCCEEDED(disassemble(words.data(), FALSE, nullptr, &text)) && text) {
    swprintf_s(suffix, L"\\%s-%08x.asm", prefix, hash);
    if (FILE* f = _wfopen((directory + suffix).c_str(), L"wb")) {
      std::fwrite(text->GetBufferPointer(), 1, text->GetBufferSize(), f);
      std::fclose(f);
    }
    text->Release();
  }
  ++shaders;
  return hash;
}
void Matrix(const char* name, IDirect3DDevice9* dev, D3DTRANSFORMSTATETYPE type) {
  D3DMATRIX m{};
  const auto hr = dev->GetTransform(type, &m);
  std::fprintf(output, ",\"%s\":{\"hr\":%ld,\"values\":[", name, long(hr));
  for (unsigned i = 0; i < 16; ++i) std::fprintf(output, "%s%.9g", i ? "," : "", double(m.m[i / 4][i % 4]));
  std::fputs("]}", output);
}
void Capture(IDirect3DDevice9* dev, const char* api, D3DPRIMITIVETYPE primitive, UINT count,
             const void* data = nullptr, UINT user_stride = 0, UINT vertex_limit = 3, UINT first_vertex = 0) {
  if (!output) return;
  ++draw;
  if (frame > frame_limit || frame % 120 != 0) return;
  DWORD fvf = 0;
  dev->GetFVF(&fvf);
  IDirect3DVertexShader9* vs = nullptr;
  IDirect3DPixelShader9* ps = nullptr;
  dev->GetVertexShader(&vs);
  dev->GetPixelShader(&ps);
  UINT offset = 0, stride = user_stride;
  IDirect3DVertexBuffer9* buffer = nullptr;
  if (!data) {
    dev->GetStreamSource(0, &buffer, &offset, &stride);
  }
  float camera[16]{};
  dev->GetVertexShaderConstantF(0, camera, 4);
  IDirect3DSurface9* current_target = nullptr;
  dev->GetRenderTarget(0, &current_target);
  char key[180];
  std::snprintf(key, sizeof(key), "%s-%p-%p-%lx-%u-%u-%p-%08x", api, vs, ps, fvf, stride, unsigned(primitive),
                current_target, Hash(camera, sizeof(camera)));
  if (current_target) current_target->Release();
  if (seen.size() >= 256 || !seen.insert(key).second) {
    if (vs) vs->Release();
    if (ps) ps->Release();
    if (buffer) buffer->Release();
    return;
  }
  const auto vhash = SaveShader(vs, L"vs"), phash = SaveShader(ps, L"ps");
  D3DVIEWPORT9 viewport{};
  dev->GetViewport(&viewport);
  IDirect3DSurface9* target = nullptr;
  D3DSURFACE_DESC target_desc{};
  if (SUCCEEDED(dev->GetRenderTarget(0, &target))) {
    target->GetDesc(&target_desc);
    target->Release();
  }
  std::fprintf(
      output,
      "{\"frame\":%u,\"draw\":%u,\"api\":\"%s\",\"primitive\":%u,\"count\":%u,\"fvf\":%lu,"
      "\"stride\":%u,\"vs\":\"%08x\",\"ps\":\"%08x\",\"viewport\":[%lu,%lu,%lu,%lu],\"target\":[%u,%u,%u]",
      frame, draw, api, unsigned(primitive), count, fvf, stride, vhash, phash, viewport.X, viewport.Y,
      viewport.Width, viewport.Height, target_desc.Width, target_desc.Height, unsigned(target_desc.Format));
  Matrix("world", dev, D3DTS_WORLD);
  Matrix("view", dev, D3DTS_VIEW);
  Matrix("projection", dev, D3DTS_PROJECTION);
  std::fputs(",\"textures\":[", output);
  bool comma = false;
  for (UINT slot = 0; slot < 8; ++slot) {
    IDirect3DBaseTexture9* source = nullptr;
    IDirect3DTexture9* texture = nullptr;
    dev->GetTexture(slot, &source);
    if (source && SUCCEEDED(source->QueryInterface(__uuidof(IDirect3DTexture9), reinterpret_cast<void**>(&texture)))) {
      D3DSURFACE_DESC desc{};
      texture->GetLevelDesc(0, &desc);
      std::fprintf(output, "%s[%u,\"%p\",%u,%u,%lu]", comma ? "," : "", slot, texture,
                   desc.Width, desc.Height, desc.Usage);
      comma = true;
      texture->Release();
    }
    if (source) source->Release();
  }
  std::fputs("]", output);
  IDirect3DTexture9* target_texture = nullptr;
  IDirect3DSurface9* target_surface = nullptr;
  dev->GetRenderTarget(0, &target_surface);
  if (target_surface && SUCCEEDED(target_surface->GetContainer(__uuidof(IDirect3DTexture9), reinterpret_cast<void**>(&target_texture)))) {
    std::fprintf(output, ",\"target_texture\":\"%p\"", target_texture);
    target_texture->Release();
  }
  if (target_surface) target_surface->Release();
  D3DVERTEXELEMENT9 decl[MAXD3DDECLLENGTH + 1];
  UINT elements = MAXD3DDECLLENGTH + 1;
  IDirect3DVertexDeclaration9* declaration = nullptr;
  if (SUCCEEDED(dev->GetVertexDeclaration(&declaration)) && declaration) {
    if (SUCCEEDED(declaration->GetDeclaration(decl, &elements))) {
      std::fputs(",\"declaration\":[", output);
      for (UINT i = 0; i < elements; ++i)
        std::fprintf(output, "%s[%u,%u,%u,%u,%u]", i ? "," : "", decl[i].Stream, decl[i].Offset, decl[i].Type,
                     decl[i].Usage, decl[i].UsageIndex);
      std::fputs("]", output);
    }
    declaration->Release();
  }
  // Write constants separately so the draw summary stays small. Slots are recorded exactly, without guessed
  // labels.
  float constants[256 * 4]{};
  if (vs && SUCCEEDED(dev->GetVertexShaderConstantF(0, constants, 256))) {
    wchar_t name[100];
    swprintf_s(name, L"\\constants-f%04u-d%04u-vs%08x.bin", frame, draw, vhash);
    if (FILE* f = _wfopen((directory + name).c_str(), L"wb")) {
      std::fwrite(constants, 1, sizeof(constants), f);
      std::fclose(f);
    }
  }
  bool locked = false;
  if (!data && buffer && stride >= 12 && stride <= 256) {
    D3DVERTEXBUFFER_DESC desc{};
    const uint64_t begin = uint64_t(offset) + uint64_t(first_vertex) * stride;
    if (SUCCEEDED(buffer->GetDesc(&desc)) && begin < desc.Size) {
      const UINT available = UINT((desc.Size - begin) / stride);
      vertex_limit = std::min({vertex_limit, available, 256u});
      void* mapped = nullptr;
      const UINT size = vertex_limit * stride;
      if (size && SUCCEEDED(buffer->Lock(UINT(begin), size, &mapped, 0))) {
        data = mapped;
        locked = true;
      }
    }
  }
  if (data && stride >= 12 && stride <= 256 && vertex_limit) {
    const auto* bytes = static_cast<const unsigned char*>(data);
    std::fputs(",\"first_vertices\":[", output);
    const UINT vertices =
        std::min(vertex_limit, count == 0                                                    ? 0u
                               : primitive == D3DPT_POINTLIST                                ? 1u
                               : primitive == D3DPT_LINELIST || primitive == D3DPT_LINESTRIP ? 2u
                                                                                             : 3u);
    for (UINT i = 0; i < vertices; ++i) {
      std::fputs(i ? ",[" : "[", output);
      for (UINT j = 0; j < std::min(stride / 4, 8u); ++j) {
        float value;
        std::memcpy(&value, bytes + i * stride + j * 4, 4);
        if (std::isfinite(value))
          std::fprintf(output, "%s%.9g", j ? "," : "", double(value));
        else
          std::fputs(j ? ",null" : "null", output);
      }
      std::fputs("]", output);
    }
    std::fputs("]", output);
    float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
    const unsigned sampled = std::min(vertex_limit, 256u);
    for (unsigned i = 0; i < sampled; ++i) {
      float xyz[3];
      std::memcpy(xyz, bytes + i * stride, 12);
      for (unsigned c = 0; c < 3; ++c) if (std::isfinite(xyz[c])) {
        lo[c] = std::min(lo[c], xyz[c]); hi[c] = std::max(hi[c], xyz[c]);
      }
    }
    std::fprintf(output, ",\"position_bounds\":[%.9g,%.9g,%.9g,%.9g,%.9g,%.9g]",
                 lo[0],lo[1],lo[2],hi[0],hi[1],hi[2]);
  }
  std::fputs("}\n", output);
  std::fflush(output);
  if (vs) vs->Release();
  if (ps) ps->Release();
  if (locked) buffer->Unlock();
  if (buffer) buffer->Release();
}
UINT VertexCount(D3DPRIMITIVETYPE p, UINT n) {
  return p == D3DPT_TRIANGLELIST ? n * 3 : p == D3DPT_LINELIST ? n * 2 :
         p == D3DPT_LINESTRIP ? n + 1 : p == D3DPT_POINTLIST ? n : n + 2;
}
HRESULT STDMETHODCALLTYPE HookDP(IDirect3DDevice9* d, D3DPRIMITIVETYPE p, UINT start, UINT n) {
  Capture(d, "DrawPrimitive", p, n, nullptr, 0, VertexCount(p, n), start);
  return sgstereo::Draw(d, {p, n, nullptr, 0, VertexCount(p, n), start}, [&] { return original_dp(d, p, start, n); });
}
HRESULT STDMETHODCALLTYPE HookDIP(IDirect3DDevice9* d, D3DPRIMITIVETYPE p, INT base, UINT first, UINT num,
                                  UINT start, UINT n) {
  Capture(d, "DrawIndexedPrimitive", p, n, nullptr, 0, num, base + first);
  return sgstereo::Draw(d, {p, n, nullptr, 0, num, UINT(base + first)}, [&] { return original_dip(d, p, base, first, num, start, n); });
}
HRESULT STDMETHODCALLTYPE HookDPUP(IDirect3DDevice9* d, D3DPRIMITIVETYPE p, UINT n, const void* v,
                                   UINT stride) {
  Capture(d, "DrawPrimitiveUP", p, n, v, stride, VertexCount(p, n));
  return sgstereo::Draw(d, {p, n, v, stride, VertexCount(p, n)},
                        [&] { return original_dpup(d, p, n, v, stride); });
}
HRESULT STDMETHODCALLTYPE HookDIPUP(IDirect3DDevice9* d, D3DPRIMITIVETYPE p, UINT first, UINT num, UINT n,
                                    const void* indices, D3DFORMAT format, const void* v, UINT stride) {
  Capture(d, "DrawIndexedPrimitiveUP", p, n, v, stride, num);
  return sgstereo::Draw(d, {p, n, v, stride, num},
                        [&] { return original_dipup(d, p, first, num, n, indices, format, v, stride); });
}
void Patch(IDirect3DDevice9* dev, int index, void* hook, void** original) {
  auto** table = *reinterpret_cast<void***>(dev);
  if (table[index] == hook) return;
  DWORD protect;
  if (!VirtualProtect(&table[index], sizeof(void*), PAGE_READWRITE, &protect)) return;
  *original = table[index];
  table[index] = hook;
  VirtualProtect(&table[index], sizeof(void*), protect, &protect);
}
void InstallDrawHooks(IDirect3DDevice9* device) {
  Patch(device, 81, reinterpret_cast<void*>(&HookDP), reinterpret_cast<void**>(&original_dp));
  Patch(device, 82, reinterpret_cast<void*>(&HookDIP), reinterpret_cast<void**>(&original_dip));
  Patch(device, 83, reinterpret_cast<void*>(&HookDPUP), reinterpret_cast<void**>(&original_dpup));
  Patch(device, 84, reinterpret_cast<void*>(&HookDIPUP), reinterpret_cast<void**>(&original_dipup));
}
}  // namespace
void Install(IDirect3DDevice9* device, Logger logger) {
  if (sgstereo::Enabled()) InstallDrawHooks(device);
  if (output) return;
  wchar_t path[32768];
  DWORD n = GetEnvironmentVariableW(L"SG_RENDER_PROBE", path, DWORD(std::size(path)));
  bool file_auto_close = false;
  if (!n) {
    // Steam launches the game itself, without inheriting a helper launcher's environment.
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    if (wchar_t* slash = wcsrchr(exe, L'\\')) slash[1] = 0;
    if (FILE* file = _wfopen((std::wstring(exe) + L"sg_render_probe.txt").c_str(), L"rt, ccs=UTF-8")) {
      if (std::fgetws(path, int(std::size(path)), file)) {
        path[std::wcscspn(path, L"\r\n")] = 0;
        n = DWORD(std::wcslen(path));
        wchar_t close_flag[8]{};
        if (std::fgetws(close_flag, 8, file)) file_auto_close = close_flag[0] == L'1';
        wchar_t limit_text[16]{};
        if (std::fgetws(limit_text, 16, file))
          frame_limit = unsigned(std::clamp(std::wcstoul(limit_text, nullptr, 10), 120ul, 7200ul));
      }
      std::fclose(file);
    }
  }
  if (!n || n >= std::size(path)) return;
  directory = path;
  log = logger;
  wchar_t close_value[8]{};
  auto_close =
      GetEnvironmentVariableW(L"SG_RENDER_PROBE_AUTOCLOSE", close_value, 8) > 0 && close_value[0] == L'1';
  auto_close = auto_close || file_auto_close;
  D3DDEVICE_CREATION_PARAMETERS creation{};
  if (SUCCEEDED(device->GetCreationParameters(&creation))) window = creation.hFocusWindow;
  output = _wfopen((directory + L"\\draws.jsonl").c_str(), L"w");
  if (!output) {
    log("[SG-VR-PROBE] Cannot open capture output\n");
    return;
  }
  projections_output = _wfopen((directory + L"\\projections.jsonl").c_str(), L"w");
  InstallDrawHooks(device);
  log("[SG-VR-PROBE] capturing frames 0..%u at 120-frame intervals\n", frame_limit);
}
void Present() {
  if (!output) return;
  if (frame % 120 == 0)
    log("[SG-VR-PROBE] frame %u, %u draws, %zu variants, %u shader programs\n", frame, draw, seen.size(),
        shaders);
  ++frame;
  draw = 0;
  seen.clear();
  if (frame > frame_limit) {
    std::fclose(output);
    output = nullptr;
    if (projections_output) {
      std::fclose(projections_output);
      projections_output = nullptr;
    }
    log("[SG-VR-PROBE] capture complete\n");
    if (auto_close && window) PostMessageW(window, WM_CLOSE, 0, 0);
  }
}
bool Enabled() {
  return output != nullptr;
}
void Projection(const char* kind, const D3DMATRIX& matrix) {
  if (!projections_output || projections_seen.size() >= 64 ||
      !projections_seen.insert(Hash(&matrix, sizeof(matrix))).second)
    return;
  std::fprintf(projections_output, "{\"frame\":%u,\"kind\":\"%s\",\"matrix\":[", frame, kind);
  for (unsigned i = 0; i < 16; ++i)
    std::fprintf(projections_output, "%s%.9g", i ? "," : "", double(matrix.m[i / 4][i % 4]));
  std::fputs("]}\n", projections_output);
  std::fflush(projections_output);
}
}  // namespace sgprobe
