#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d9.h>
#include <wrl/client.h>
#include "stereo_renderer.h"
#include "stereo_camera.h"
#include "openxr_bridge.h"
#include "placement.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>
using Microsoft::WRL::ComPtr;

namespace sgstereo {
namespace {
struct Config {
  int mode = 0, frames = 0;
  float scale = 0.002f, distance = 1.0f, yaw = 0, head_x = 0;
  unsigned render_scale = 4;
  unsigned preview_turn_frame = 0;
  bool capture_targets = false;
  std::wstring capture;
  std::vector<std::string> disabled_layers;
};
std::wstring Trim(std::wstring text) {
  const auto first = text.find_first_not_of(L" \t\r\n");
  if (first == std::wstring::npos) return {};
  return text.substr(first, text.find_last_not_of(L" \t\r\n") - first + 1);
}
Config ReadConfig() {
  Config c;
  wchar_t exe[MAX_PATH];
  GetModuleFileNameW(nullptr, exe, MAX_PATH);
  if (auto* slash = wcsrchr(exe, L'\\')) slash[1] = 0;
  FILE* f = _wfopen((std::wstring(exe) + L"sg_vr.txt").c_str(), L"rt, ccs=UTF-8");
  if (!f) return c;
  wchar_t line[32768];
  while (std::fgetws(line, int(std::size(line)), f)) {
    std::wstring text = line;
    const auto equal = text.find(L'=');
    if (equal == std::wstring::npos) continue;
    const auto key = Trim(text.substr(0, equal)), value = Trim(text.substr(equal + 1));
    if (key == L"mode")
      c.mode = value == L"openxr" ? 2 : value == L"preview" ? 1 : 0;
    else if (key == L"scale")
      c.scale = float(std::wcstod(value.c_str(), nullptr));
    else if (key == L"distance")
      c.distance = float(std::wcstod(value.c_str(), nullptr));
    else if (key == L"render_scale")
      c.render_scale = std::clamp(unsigned(std::wcstoul(value.c_str(), nullptr, 10)), 1u, 4u);
    else if (key == L"preview_yaw")
      c.yaw = float(std::wcstod(value.c_str(), nullptr));
    else if (key == L"preview_turn_frame")
      c.preview_turn_frame = unsigned(std::wcstoul(value.c_str(), nullptr, 10));
    else if (key == L"preview_x")
      c.head_x = float(std::wcstod(value.c_str(), nullptr));
    else if (key == L"capture_frames")
      c.frames = std::clamp(_wtoi(value.c_str()), 0, 7200);
    else if (key == L"capture_dir")
      c.capture = value;
    else if (key == L"capture_targets")
      c.capture_targets = value == L"1";
    else if (key == L"disable_layer" && !value.empty() && value.size() <= 256 &&
             value.find_first_not_of(L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_") ==
                 std::wstring::npos)
    {
      std::string name;
      name.reserve(value.size());
      for(wchar_t ch:value)name.push_back(static_cast<char>(ch));
      c.disabled_layers.push_back(std::move(name));
    }
  }
  std::fclose(f);
  return c;
}
struct TexturePair {
  ComPtr<IDirect3DTexture9> original;
  std::array<ComPtr<IDirect3DTexture9>, 2> textures;
  bool tracked = false;
  bool material = false;
  bool scene = false;
  unsigned last_frame = ~0u;
  std::array<stereo::View, 2> views;
  std::array<ComPtr<IDirect3DTexture9>, 2> history;
  std::array<unsigned, 2> history_frame{{~0u, ~0u}};
  unsigned revision = 0;
  std::array<unsigned, 2> history_revision{};
  std::array<bool, 2> history_plane{};
};
struct SurfacePair {
  ComPtr<IDirect3DSurface9> original;
  std::array<ComPtr<IDirect3DSurface9>, 2> surfaces;
  bool tracked = false;
  bool scene = false;
};
struct Snapshot {
  ComPtr<IDirect3DSurface9> target, depth;
  std::array<ComPtr<IDirect3DBaseTexture9>, 16> textures;
  D3DVIEWPORT9 viewport{};
  RECT scissor{};
  ComPtr<IDirect3DVertexShader9> shader;
  float point_size[4]{};
  Matrix position;
  explicit Snapshot(IDirect3DDevice9* dev) {
    dev->GetRenderTarget(0, &target);
    dev->GetDepthStencilSurface(&depth);
    dev->GetViewport(&viewport);
    dev->GetScissorRect(&scissor);
    dev->GetVertexShader(&shader);
    dev->GetVertexShaderConstantF(4, point_size, 1);
    for (unsigned i = 0; i < textures.size(); ++i) dev->GetTexture(i, &textures[i]);
    dev->GetVertexShaderConstantF(0, &position.m[0][0], 4);
  }
  void Restore(IDirect3DDevice9* dev) {
    for (unsigned i = 0; i < textures.size(); ++i) dev->SetTexture(i, nullptr);
    dev->SetDepthStencilSurface(nullptr);
    dev->SetRenderTarget(0, target.Get());
    dev->SetDepthStencilSurface(depth.Get());
    dev->SetViewport(&viewport);
    dev->SetScissorRect(&scissor);
    dev->SetVertexShader(shader.Get());
    dev->SetVertexShaderConstantF(4, point_size, 1);
    for (unsigned i = 0; i < textures.size(); ++i) dev->SetTexture(i, textures[i].Get());
    dev->SetVertexShaderConstantF(0, &position.m[0][0], 4);
  }
};
using ClearFn = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, DWORD, const D3DRECT*, DWORD, D3DCOLOR, float,
                                            DWORD);
ClearFn original_clear = nullptr;
using StretchFn = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, IDirect3DSurface9*, const RECT*,
                                              IDirect3DSurface9*, const RECT*, D3DTEXTUREFILTERTYPE);
using FillFn = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, IDirect3DSurface9*, const RECT*, D3DCOLOR);
using UpdateSurfaceFn = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, IDirect3DSurface9*, const RECT*,
                                                    IDirect3DSurface9*, const POINT*);
using UpdateTextureFn = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, IDirect3DBaseTexture9*,
                                                    IDirect3DBaseTexture9*);
StretchFn original_stretch = nullptr;
FillFn original_fill = nullptr;
UpdateSurfaceFn original_update_surface = nullptr;
UpdateTextureFn original_update_texture = nullptr;
thread_local unsigned internal_calls = 0;
struct InternalScope {
  InternalScope() { ++internal_calls; }
  ~InternalScope() { --internal_calls; }
};
struct ShaderBuffer : IUnknown {
  virtual void* STDMETHODCALLTYPE GetBufferPointer() = 0;
  virtual DWORD STDMETHODCALLTYPE GetBufferSize() = 0;
};
const RECT* MapRect(const RECT* rect, IDirect3DSurface9* original, IDirect3DSurface9* mapped, RECT& out) {
  if (!rect) return nullptr;
  D3DSURFACE_DESC a{}, b{};
  if (FAILED(original->GetDesc(&a)) || FAILED(mapped->GetDesc(&b))) return rect;
  out = {LONG(std::lround(double(rect->left) * b.Width / a.Width)),
         LONG(std::lround(double(rect->top) * b.Height / a.Height)),
         LONG(std::lround(double(rect->right) * b.Width / a.Width)),
         LONG(std::lround(double(rect->bottom) * b.Height / a.Height))};
  return &out;
}
LRESULT CALLBACK WindowProc(HWND, UINT, WPARAM, LPARAM);
struct State {
  IDirect3DDevice9* device = nullptr;
  Logger log = nullptr;
  Config config;
  Placement placement;
  ULONGLONG placement_tick = 0;
  HWND window = nullptr;
  WNDPROC previous_proc = nullptr;
  std::map<IDirect3DTexture9*, TexturePair> textures;
  std::map<IDirect3DSurface9*, SurfacePair> surfaces, depths;
  struct ProjectionPair {
    Matrix projection, inverse;
  };
  std::vector<ProjectionPair> projections;
  ProjectionPair active_camera;
  bool active_camera_valid = false;
  bool projected_grid_logged = false;
  struct Shader {
    ComPtr<IDirect3DVertexShader9> object;
    uint32_t hash;
    std::map<float, ComPtr<IDirect3DVertexShader9>> point_variants;
    ComPtr<IDirect3DVertexShader9> screen_variant;
  };
  std::map<IDirect3DVertexShader9*, Shader> shaders;
  struct PixelShader {
    ComPtr<IDirect3DPixelShader9> object;
    unsigned samplers = 0;
  };
  std::map<IDirect3DPixelShader9*, PixelShader> pixel_shaders;
  std::unique_ptr<OpenXRBridge> bridge;
  ComPtr<IDirect3DVertexShader9> history_vs;
  ComPtr<IDirect3DPixelShader9> history_ps;
  bool effect_inputs_logged = false;
  ComPtr<IDirect3DSurface9> readback, resolved;
  std::array<stereo::View, 2> eyes;
  bool begun = false, render = false, failed = false, f9 = false;
  unsigned frame = 0, transformed = 0, draws = 0;
  unsigned screen_transforms = 0;
  uint32_t current_shader = 0;
  std::string error;
  D3DCAPS9 caps{};
  unsigned desktop_w = 0, desktop_h = 0, output_w = 0, output_h = 0;
  std::pair<UINT, UINT> RenderSize(UINT width, UINT height) const {
    if (width == desktop_w && height == desktop_h) return {output_w, output_h};
    return {std::min<UINT>(width * config.render_scale, caps.MaxTextureWidth),
            std::min<UINT>(height * config.render_scale, caps.MaxTextureHeight)};
  }
  ~State() {
    if (window && previous_proc &&
        reinterpret_cast<WNDPROC>(GetWindowLongPtrW(window, GWLP_WNDPROC)) == WindowProc)
      SetWindowLongPtrW(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(previous_proc));
  }
  void Fail(const std::string& message) {
    if (failed) return;
    failed = true;
    error = message;
    log("[SG-VR] ERROR: %s\n", message.c_str());
    MessageBoxA(window, message.c_str(), "Space Giraffe VR", MB_OK | MB_ICONERROR);
    if (window) PostMessageW(window, WM_CLOSE, 0, 0);
  }
  bool StartFrame() {
    if (begun) return render;
    if (failed) return false;
    begun = true;
    if (bridge) {
      bool quit = false;
      if (!bridge->Begin(render, quit, error)) {
        Fail(error);
        return false;
      }
      if (quit) {
        if (window) PostMessageW(window, WM_CLOSE, 0, 0);
        render = false;
      }
      if (render)
        for (unsigned i = 0; i < 2; ++i) eyes[i] = bridge->Eye(i);
    } else
      render = true;
    if (!bridge && config.preview_turn_frame && frame == config.preview_turn_frame) {
      const float yaw = config.yaw * 3.14159265358979323846f / 180;
      for (unsigned i = 0; i < 2; ++i) {
        eyes[i].eye.orientation = {0, std::sin(yaw / 2), 0, std::cos(yaw / 2)};
        const auto p = stereo::Rotate(eyes[i].eye.orientation, {i ? 0.032f : -0.032f, 0, 0});
        eyes[i].eye.position = {p.x + config.head_x, p.y, p.z};
      }
    }
    if (bridge) {
      const auto now = GetTickCount64();
      const float seconds = placement_tick ? float(now - placement_tick) * 0.001f : 0;
      placement_tick = now;
      GamepadState controls;
      if (render && bridge->ReadGamepad(controls)) placement.Move(controls.right_x, controls.right_y, seconds);
    }
    for (auto& eye : eyes) {
      eye.metres_per_unit = config.scale;
      eye.distance = placement.distance;
      if (bridge) eye.eye.position.y -= placement.height;
    }
    return render;
  }
  TexturePair* Texture(IDirect3DTexture9* texture) {
    auto found = textures.find(texture);
    if (found != textures.end()) return &found->second;
    D3DSURFACE_DESC desc{};
    if (FAILED(texture->GetLevelDesc(0, &desc))) return nullptr;
    TexturePair pair;
    pair.original = texture;
    const auto size = RenderSize(desc.Width, desc.Height);
    log("[SG-VR] RT texture %p: %ux%u -> %ux%u, %u mip levels, usage %08lx\n", texture, desc.Width, desc.Height,
        size.first, size.second, texture->GetLevelCount(), desc.Usage);
    for (unsigned eye = 0; eye < 2; ++eye) {
      if (FAILED(device->CreateTexture(size.first, size.second, texture->GetLevelCount(),
                                       D3DUSAGE_RENDERTARGET, desc.Format, D3DPOOL_DEFAULT,
                                       &pair.textures[eye], nullptr)))
        return nullptr;
      for (UINT level = 0; level < texture->GetLevelCount(); ++level) {
        ComPtr<IDirect3DSurface9> surface;
        if (SUCCEEDED(pair.textures[eye]->GetSurfaceLevel(level, &surface)))
          device->ColorFill(surface.Get(), nullptr, 0);
      }
    }
    return &textures.emplace(texture, std::move(pair)).first->second;
  }
  SurfacePair* Colour(IDirect3DSurface9* surface) {
    if (!surface) return nullptr;
    auto found = surfaces.find(surface);
    if (found != surfaces.end()) return &found->second;
    D3DSURFACE_DESC desc{};
    if (FAILED(surface->GetDesc(&desc))) return nullptr;
    SurfacePair pair;
    pair.original = surface;
    ComPtr<IDirect3DTexture9> original_texture;
    if (SUCCEEDED(surface->GetContainer(IID_PPV_ARGS(&original_texture)))) {
      auto* texture = Texture(original_texture.Get());
      if (!texture) return nullptr;
      UINT level = 0;
      for (; level < original_texture->GetLevelCount(); ++level) {
        D3DSURFACE_DESC candidate{};
        original_texture->GetLevelDesc(level, &candidate);
        if (candidate.Width == desc.Width && candidate.Height == desc.Height) break;
      }
      if (level >= original_texture->GetLevelCount()) return nullptr;
      for (unsigned eye = 0; eye < 2; ++eye)
        if (FAILED(texture->textures[eye]->GetSurfaceLevel(level, &pair.surfaces[eye]))) return nullptr;
    } else
      for (unsigned eye = 0; eye < 2; ++eye) {
        const auto size = RenderSize(desc.Width, desc.Height);
        if (FAILED(device->CreateRenderTarget(size.first, size.second, desc.Format, desc.MultiSampleType,
                                              desc.MultiSampleQuality, FALSE, &pair.surfaces[eye], nullptr)))
          return nullptr;
        device->ColorFill(pair.surfaces[eye].Get(), nullptr, 0);
      }
    return &surfaces.emplace(surface, std::move(pair)).first->second;
  }
  SurfacePair* Depth(IDirect3DSurface9* surface, UINT target_width, UINT target_height) {
    if (!surface) return nullptr;
    auto found = depths.find(surface);
    if (found != depths.end()) {
      D3DSURFACE_DESC existing{};
      found->second.surfaces[0]->GetDesc(&existing);
      if (existing.Width >= target_width && existing.Height >= target_height) return &found->second;
      target_width = std::max(target_width, existing.Width);
      target_height = std::max(target_height, existing.Height);
    }
    D3DSURFACE_DESC desc{};
    if (FAILED(surface->GetDesc(&desc))) return nullptr;
    SurfacePair pair;
    pair.original = surface;
    const auto base = RenderSize(desc.Width, desc.Height);
    const auto size = std::make_pair(std::max(base.first, target_width), std::max(base.second, target_height));
    for (unsigned eye = 0; eye < 2; ++eye)
      if (FAILED(device->CreateDepthStencilSurface(size.first, size.second, desc.Format, desc.MultiSampleType,
                                                   desc.MultiSampleQuality, FALSE, &pair.surfaces[eye],
                                                   nullptr)))
        return nullptr;
    log("[SG-VR] depth surface %ux%u -> %ux%u\n", desc.Width, desc.Height, size.first, size.second);
    return &depths.insert_or_assign(surface, std::move(pair)).first->second;
  }
  IDirect3DSurface9* ReadSurface(IDirect3DSurface9* surface, unsigned eye) {
    auto found = surfaces.find(surface);
    if (found != surfaces.end()) return found->second.surfaces[eye].Get();
    ComPtr<IDirect3DTexture9> texture;
    if (surface && SUCCEEDED(surface->GetContainer(IID_PPV_ARGS(&texture))) &&
        textures.count(texture.Get())) {
      auto* pair = Colour(surface);
      if (pair) return pair->surfaces[eye].Get();
    }
    return surface;
  }
  bool IsColourTarget(IDirect3DSurface9* surface) {
    D3DSURFACE_DESC desc{};
    return surface && SUCCEEDED(surface->GetDesc(&desc)) && (desc.Usage & D3DUSAGE_RENDERTARGET) != 0;
  }
  bool Tracked(IDirect3DSurface9* surface) {
    ComPtr<IDirect3DTexture9> texture;
    if (surface && SUCCEEDED(surface->GetContainer(IID_PPV_ARGS(&texture)))) {
      const auto found = textures.find(texture.Get());
      return found != textures.end() && found->second.tracked;
    }
    const auto found = surfaces.find(surface);
    return found != surfaces.end() && found->second.tracked;
  }
  unsigned Samplers() {
    ComPtr<IDirect3DPixelShader9> shader;
    device->GetPixelShader(&shader);
    unsigned samplers = 0xffff;
    if (shader) {
      auto found = pixel_shaders.find(shader.Get());
      if (found == pixel_shaders.end()) {
        UINT bytes = 0;
        if (SUCCEEDED(shader->GetFunction(nullptr, &bytes)) && bytes <= 1048576 && !(bytes % 4)) {
          std::vector<DWORD> code(bytes / 4);
          if (SUCCEEDED(shader->GetFunction(code.data(), &bytes)) && !code.empty() &&
              D3DSHADER_VERSION_MAJOR(code[0]) >= 2) {
            samplers = 0;
            for (size_t i = 1; i < code.size();) {
              const auto opcode = code[i] & D3DSI_OPCODE_MASK;
              if (opcode == D3DSIO_END) break;
              const size_t length = opcode == D3DSIO_COMMENT
                  ? ((code[i] & D3DSI_COMMENTSIZE_MASK) >> D3DSI_COMMENTSIZE_SHIFT)
                  : ((code[i] & D3DSI_INSTLENGTH_MASK) >> D3DSI_INSTLENGTH_SHIFT);
              if (i + length >= code.size()) break;
              // Some shipped shaders declare s1 but never sample it. Declarations
              // alone would mistake stale bindings for live material/image inputs.
              if ((opcode == D3DSIO_TEX || opcode == D3DSIO_TEXLDD || opcode == D3DSIO_TEXLDL) && length >= 3) {
                const auto reg = code[i + 3];
                const unsigned type = ((reg & D3DSP_REGTYPE_MASK) >> D3DSP_REGTYPE_SHIFT) |
                                      ((reg & D3DSP_REGTYPE_MASK2) >> D3DSP_REGTYPE_SHIFT2);
                const unsigned slot = reg & D3DSP_REGNUM_MASK;
                if (type == D3DSPR_SAMPLER && slot < 16) samplers |= 1u << slot;
              }
              i += length + 1;
            }
          }
        }
        found = pixel_shaders.emplace(shader.Get(), PixelShader{shader, samplers}).first;
      }
      samplers = found->second.samplers;
    }
    return samplers;
  }
  void MaterialSources(const Snapshot& snapshot) {
    const auto samplers = Samplers();
    for (unsigned slot = 0; slot < snapshot.textures.size(); ++slot) {
      if (!(samplers & (1u << slot))) continue;
      ComPtr<IDirect3DTexture9> texture;
      if (snapshot.textures[slot] && SUCCEEDED(snapshot.textures[slot]->QueryInterface(IID_PPV_ARGS(&texture)))) {
        const auto found = textures.find(texture.Get());
        if (found != textures.end() && !found->second.material) {
          found->second.material = true;
          D3DSURFACE_DESC desc{};
          texture->GetLevelDesc(0, &desc);
          log("[SG-VR] material texture %p: %ux%u, preserve original projection\n", texture.Get(), desc.Width, desc.Height);
        }
      }
    }
  }
  bool TrackedSources(const Snapshot& snapshot) {
    const auto samplers = Samplers();
    for (unsigned slot = 0; slot < snapshot.textures.size(); ++slot) {
      if (!(samplers & (1u << slot))) continue;
      const auto& source = snapshot.textures[slot];
      ComPtr<IDirect3DTexture9> texture;
      if (source && SUCCEEDED(source->QueryInterface(IID_PPV_ARGS(&texture)))) {
        const auto found = textures.find(texture.Get());
        if (found != textures.end() && found->second.tracked) return true;
      }
    }
    return false;
  }
  bool SceneTarget(IDirect3DSurface9* surface) {
    ComPtr<IDirect3DTexture9> texture;
    if (surface && SUCCEEDED(surface->GetContainer(IID_PPV_ARGS(&texture)))) {
      const auto found = textures.find(texture.Get());
      return found != textures.end() && found->second.scene;
    }
    const auto found = surfaces.find(surface);
    return found != surfaces.end() && found->second.scene;
  }
  void SceneSources(const Snapshot& snapshot) {
    const auto samplers = Samplers();
    for (unsigned slot = 0; slot < snapshot.textures.size(); ++slot) {
      if (!(samplers & (1u << slot))) continue;
      ComPtr<IDirect3DTexture9> texture;
      if (snapshot.textures[slot] && SUCCEEDED(snapshot.textures[slot]->QueryInterface(IID_PPV_ARGS(&texture)))) {
        const auto found = textures.find(texture.Get());
        if (found != textures.end()) found->second.scene = true;
      }
    }
  }
  void MarkTarget(IDirect3DSurface9* surface, bool tracked, bool replace = false) {
    ComPtr<IDirect3DTexture9> texture;
    if (surface && SUCCEEDED(surface->GetContainer(IID_PPV_ARGS(&texture)))) {
      const auto found = textures.find(texture.Get());
      if (found != textures.end()) {
        ++found->second.revision;
        found->second.tracked = tracked || (!replace && found->second.tracked);
        found->second.scene |= tracked;
        if (tracked) {
          found->second.last_frame = frame;
          found->second.views = eyes;
        }
      }
    } else {
      const auto found = surfaces.find(surface);
      if (found != surfaces.end()) {
        found->second.tracked = tracked || (!replace && found->second.tracked);
        found->second.scene |= tracked;
      }
    }
  }
  bool ReprojectHistory(TexturePair& texture, unsigned eye, bool image_plane = false) {
    if (texture.history_frame[eye] == frame && texture.history_revision[eye] == texture.revision &&
        texture.history_plane[eye] == image_plane) return true;
    const auto correction = image_plane
        ? HudCorrection(eyes[eye], float(desktop_w) / desktop_h)
        : ImageReprojection(texture.views[eye], eyes[eye]);
    D3DSURFACE_DESC desc{};
    texture.textures[eye]->GetLevelDesc(0, &desc);
    if (!texture.history[eye] && FAILED(device->CreateTexture(desc.Width, desc.Height, 1, D3DUSAGE_RENDERTARGET,
          desc.Format, D3DPOOL_DEFAULT, &texture.history[eye], nullptr))) return false;
    if (!history_vs || !history_ps) {
      using Assemble = HRESULT(WINAPI*)(const char*, UINT, const void*, void*, DWORD, ShaderBuffer**, ShaderBuffer**);
      auto module = GetModuleHandleW(L"d3dx9_40.dll");
      auto assemble = module ? reinterpret_cast<Assemble>(GetProcAddress(module, "D3DXAssembleShader")) : nullptr;
      if (!assemble) return false;
      const char vs[] = "vs_2_0\ndcl_position v0\ndcl_texcoord v1\nm4x4 r0, v0, c0\nmad r0.xy, r0.w, c4, r0\nmov oPos, r0\nmov oT0.xy, v1\n";
      const char ps[] = "ps_2_0\ndcl t0.xy\ndcl_2d s0\ntexld r0, t0, s0\nmov oC0, r0\n";
      ComPtr<ShaderBuffer> code, errors;
      if (FAILED(assemble(vs, UINT(std::strlen(vs)), nullptr, nullptr, 0, &code, &errors)) ||
          FAILED(device->CreateVertexShader(static_cast<const DWORD*>(code->GetBufferPointer()), &history_vs))) return false;
      code.Reset(); errors.Reset();
      if (FAILED(assemble(ps, UINT(std::strlen(ps)), nullptr, nullptr, 0, &code, &errors)) ||
          FAILED(device->CreatePixelShader(static_cast<const DWORD*>(code->GetBufferPointer()), &history_ps))) return false;
      log("[SG-VR] feedback-history reprojection enabled\n");
    }
    Snapshot saved(device);
    UINT frequency[2] = {1, 1};
    for (unsigned i = 0; i < 2; ++i) device->GetStreamSourceFreq(i, &frequency[i]);
    ComPtr<IDirect3DStateBlock9> states;
    if (FAILED(device->CreateStateBlock(D3DSBT_ALL, &states))) return false;
    auto render = [&] {
      for (unsigned i = 0; i < 16; ++i) device->SetTexture(i, nullptr);
      ComPtr<IDirect3DSurface9> target;
      if (FAILED(texture.history[eye]->GetSurfaceLevel(0, &target))) return false;
      device->SetDepthStencilSurface(nullptr);
      if (FAILED(device->SetRenderTarget(0, target.Get())) || FAILED(device->ColorFill(target.Get(), nullptr, 0))) return false;
      const D3DVIEWPORT9 viewport{0, 0, desc.Width, desc.Height, 0, 1};
      device->SetViewport(&viewport);
      for (auto state : {D3DRS_ZENABLE, D3DRS_ZWRITEENABLE, D3DRS_STENCILENABLE, D3DRS_ALPHABLENDENABLE,
                         D3DRS_ALPHATESTENABLE, D3DRS_SCISSORTESTENABLE, D3DRS_FOGENABLE, D3DRS_LIGHTING,
                         D3DRS_CLIPPLANEENABLE, D3DRS_SRGBWRITEENABLE}) device->SetRenderState(state, 0);
      device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
      device->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
      device->SetRenderState(D3DRS_CLIPPING, TRUE);
      for (unsigned i = 0; i < 2; ++i) device->SetStreamSourceFreq(i, 1);
      device->SetRenderState(D3DRS_COLORWRITEENABLE, 15);
      device->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
      device->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
      device->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
      device->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
      device->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
      device->SetSamplerState(0, D3DSAMP_SRGBTEXTURE, 0);
      device->SetTexture(0, texture.textures[eye].Get());
      device->SetFVF(D3DFVF_XYZ | D3DFVF_TEX1);
      device->SetVertexShader(history_vs.Get());
      device->SetPixelShader(history_ps.Get());
      device->SetVertexShaderConstantF(0, &correction.m[0][0], 4);
      const float pixel_offset[4] = {-1.0f / desc.Width, 1.0f / desc.Height, 0, 0};
      device->SetVertexShaderConstantF(4, pixel_offset, 1);
      const float quad[4][5] = {{-1,-1,0,0,1}, {-1,1,0,0,0}, {1,-1,0,1,1}, {1,1,0,1,0}};
      return SUCCEEDED(device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(quad[0])));
    };
    const bool ok = render();
    states->Apply();
    for (unsigned i = 0; i < 2; ++i) device->SetStreamSourceFreq(i, frequency[i]);
    saved.Restore(device);
    if (ok) {
      texture.history_frame[eye] = frame;
      texture.history_revision[eye] = texture.revision;
      texture.history_plane[eye] = image_plane;
      if (image_plane && !effect_inputs_logged) {
        effect_inputs_logged = true;
        log("[SG-VR] mixed-pass effect inputs reprojected independently\n");
      }
    }
    return ok;
  }
  bool Bind(const Snapshot& snapshot, unsigned eye, bool material_draw = false, bool effect_inputs = false) {
    auto* target = Colour(snapshot.target.Get());
    if (!target) return false;
    D3DSURFACE_DESC target_desc{};
    target->surfaces[eye]->GetDesc(&target_desc);
    auto* depth = snapshot.depth ? Depth(snapshot.depth.Get(), target_desc.Width, target_desc.Height) : nullptr;
    if (!target || (snapshot.depth && !depth)) return false;
    for (unsigned i = 0; i < snapshot.textures.size(); ++i) device->SetTexture(i, nullptr);
    // Unbind the old depth surface before changing the target size/format.
    device->SetDepthStencilSurface(nullptr);
    if (FAILED(device->SetRenderTarget(0, target->surfaces[eye].Get())) ||
        FAILED(device->SetDepthStencilSurface(depth ? depth->surfaces[eye].Get() : nullptr)))
      return false;
    D3DSURFACE_DESC from{}, to{};
    snapshot.target->GetDesc(&from);
    target->surfaces[eye]->GetDesc(&to);
    auto viewport = snapshot.viewport;
    const auto edge = [](UINT v, UINT a, UINT b) { return UINT((uint64_t(v) * b + a / 2) / a); };
    viewport.X = edge(snapshot.viewport.X, from.Width, to.Width);
    viewport.Y = edge(snapshot.viewport.Y, from.Height, to.Height);
    viewport.Width = edge(snapshot.viewport.X + snapshot.viewport.Width, from.Width, to.Width) - viewport.X;
    viewport.Height = edge(snapshot.viewport.Y + snapshot.viewport.Height, from.Height, to.Height) - viewport.Y;
    if (FAILED(device->SetViewport(&viewport))) return false;
    RECT scissor{};
    if (FAILED(device->SetScissorRect(MapRect(&snapshot.scissor, snapshot.target.Get(), target->surfaces[eye].Get(), scissor))))
      return false;
    const auto samplers = effect_inputs ? Samplers() : 0;
    for (unsigned i = 0; i < snapshot.textures.size(); ++i) {
      IDirect3DBaseTexture9* mapped = snapshot.textures[i].Get();
      ComPtr<IDirect3DTexture9> texture;
      if (mapped && SUCCEEDED(mapped->QueryInterface(IID_PPV_ARGS(&texture)))) {
        auto found = textures.find(texture.Get());
        if (found != textures.end() && !(material_draw && found->second.material)) {
          mapped = found->second.textures[eye].Get();
          if (effect_inputs && (samplers & (1u << i)) && !found->second.tracked) {
            if (!ReprojectHistory(found->second, eye, true)) return false;
            mapped = found->second.history[eye].Get();
          } else if (found->second.tracked && found->second.last_frame != ~0u && found->second.last_frame < frame) {
            const auto delta = ImageReprojection(found->second.views[eye], eyes[eye]);
            float change = 0;
            for (int r = 0; r < 4; ++r) for (int c = 0; c < 4; ++c)
              change = std::max(change, std::fabs(delta.m[r][c] - (r == c ? 1.0f : 0.0f)));
            if (change > 0.00001f) {
              if (!ReprojectHistory(found->second, eye)) return false;
              mapped = found->second.history[eye].Get();
            }
          }
        }
      }
      if (FAILED(device->SetTexture(i, mapped))) return false;
    }
    return true;
  }
  bool ScalePoints(const Snapshot& snapshot) {
    const auto found = shaders.find(snapshot.shader.Get());
    if (found == shaders.end() || (found->second.hash != 0xbf625118 && found->second.hash != 0xcac448ba)) return true;
    D3DVIEWPORT9 viewport{};
    device->GetViewport(&viewport);
    const float factor = float(viewport.Height) / snapshot.viewport.Height;
    if (factor == 1) return true;
    auto& variants = found->second.point_variants;
    auto variant = variants.find(factor);
    if (variant == variants.end()) {
      UINT bytes = 0;
      snapshot.shader->GetFunction(nullptr, &bytes);
      std::vector<DWORD> code(bytes / 4);
      if (FAILED(snapshot.shader->GetFunction(code.data(), &bytes))) return false;
      // The two captured point programs cap their output at a literal 40 pixels.
      // Scale both the requested size and that cap as the target resolution changes.
      for (size_t i = 1; i < code.size();) {
        const auto opcode = code[i] & D3DSI_OPCODE_MASK;
        if (opcode == D3DSIO_END) break;
        const size_t length = opcode == D3DSIO_COMMENT
            ? ((code[i] & D3DSI_COMMENTSIZE_MASK) >> D3DSI_COMMENTSIZE_SHIFT)
            : ((code[i] & D3DSI_INSTLENGTH_MASK) >> D3DSI_INSTLENGTH_SHIFT);
        if (i + length >= code.size()) return false;
        if (opcode == D3DSIO_DEF && length == 5) for (size_t j = i + 2; j <= i + 5; ++j) {
          float value;
          std::memcpy(&value, &code[j], 4);
          if (value == 40) { value *= factor; std::memcpy(&code[j], &value, 4); }
        }
        i += length + 1;
      }
      ComPtr<IDirect3DVertexShader9> replacement;
      if (FAILED(device->CreateVertexShader(code.data(), &replacement))) return false;
      variant = variants.emplace(factor, std::move(replacement)).first;
    }
    float size[4];
    std::memcpy(size, snapshot.point_size, sizeof(size));
    size[0] *= factor;
    return SUCCEEDED(device->SetVertexShader(variant->second.Get())) &&
           SUCCEEDED(device->SetVertexShaderConstantF(4, size, 1));
  }
  bool WorldShader() {
    current_shader = 0;
    ComPtr<IDirect3DVertexShader9> shader;
    if (FAILED(device->GetVertexShader(&shader)) || !shader) return false;
    auto found = shaders.find(shader.Get());
    if (found == shaders.end()) {
      UINT bytes = 0;
      if (FAILED(shader->GetFunction(nullptr, &bytes)) || bytes > 1048576) return false;
      std::vector<uint8_t> code(bytes);
      if (FAILED(shader->GetFunction(code.data(), &bytes))) return false;
      uint32_t hash = 2166136261u;
      for (auto byte : code) hash = (hash ^ byte) * 16777619u;
      found = shaders.emplace(shader.Get(), Shader{shader, hash}).first;
      log("[SG-VR] shader %08x\n", hash);
    }
    const auto hash = found->second.hash;
    current_shader = hash;
    return hash == 0x9b95cf3c || hash == 0x80150a6e || hash == 0xbf625118 || hash == 0xcac448ba;
  }
  bool ScreenShader(const Snapshot& snapshot) {
    auto found = shaders.find(snapshot.shader.Get());
    if (found == shaders.end()) return false;
    auto& entry = found->second;
    if (entry.hash != 0xc1a4387d && entry.hash != 0x61303fae) return true;
    if (!entry.screen_variant) {
      if (entry.hash == 0xc1a4387d) {
        // Same position/UV interface as the game's vs_1_1 pass, now with a matrix.
        const char source[] = "vs_2_0\ndcl_position v0\ndcl_texcoord v1\nm4x4 oPos, v0, c0\nmov oT0.xy, v1\n";
        using Assemble = HRESULT(WINAPI*)(const char*, UINT, const void*, void*, DWORD, ShaderBuffer**, ShaderBuffer**);
        auto module = GetModuleHandleW(L"d3dx9_40.dll");
        auto assemble = module ? reinterpret_cast<Assemble>(GetProcAddress(module, "D3DXAssembleShader")) : nullptr;
        ComPtr<ShaderBuffer> code, errors;
        if (!assemble || FAILED(assemble(source, UINT(std::strlen(source)), nullptr, nullptr, 0, &code, &errors)) ||
            FAILED(device->CreateVertexShader(static_cast<const DWORD*>(code->GetBufferPointer()), &entry.screen_variant))) return false;
      } else {
        UINT bytes = 0;
        snapshot.shader->GetFunction(nullptr, &bytes);
        std::vector<DWORD> code(bytes / 4);
        if (FAILED(snapshot.shader->GetFunction(code.data(), &bytes))) return false;
        bool replaced = false;
        for (size_t i = 1; i < code.size();) {
          const auto opcode = code[i] & D3DSI_OPCODE_MASK;
          if (opcode == D3DSIO_END) break;
          const size_t length = opcode == D3DSIO_COMMENT
              ? ((code[i] & D3DSI_COMMENTSIZE_MASK) >> D3DSI_COMMENTSIZE_SHIFT)
              : ((code[i] & D3DSI_INSTLENGTH_MASK) >> D3DSI_INSTLENGTH_SHIFT);
          if (i + length >= code.size()) return false;
          if (opcode == D3DSIO_MOV && length == 2) {
            const DWORD dest = code[i + 1];
            const unsigned type = ((dest & D3DSP_REGTYPE_MASK) >> D3DSP_REGTYPE_SHIFT) |
                                  ((dest & D3DSP_REGTYPE_MASK2) >> D3DSP_REGTYPE_SHIFT2);
            if (type == D3DSPR_RASTOUT && (dest & D3DSP_REGNUM_MASK) == D3DSRO_POSITION) {
              // Replace only the position copy; retain the original UV and colour program.
              code[i] = (code[i] & ~(D3DSI_OPCODE_MASK | D3DSI_INSTLENGTH_MASK)) | D3DSIO_M4x4 | (3u << D3DSI_INSTLENGTH_SHIFT);
              code.insert(code.begin() + i + 3, 0xa0e40000u);  // c0, identity swizzle
              replaced = true;
              break;
            }
          }
          i += length + 1;
        }
        if (!replaced || FAILED(device->CreateVertexShader(code.data(), &entry.screen_variant))) return false;
      }
      log("[SG-VR] tracked screen-effect shader %08x\n", entry.hash);
    }
    return SUCCEEDED(device->SetVertexShader(entry.screen_variant.Get()));
  }
  bool FullscreenQuad(const DrawInfo& info, const Matrix& matrix, bool* flat_clip = nullptr) {
    if (info.vertex_count < 4 || info.count != 2 ||
        (info.primitive != D3DPT_TRIANGLESTRIP && info.primitive != D3DPT_TRIANGLEFAN && info.primitive != D3DPT_TRIANGLELIST))
      return false;
    const void* vertices = info.vertices;
    UINT stride = info.stride;
    const UINT count = std::min(info.vertex_count, 6u);
    std::array<uint8_t, 6 * 256> copy{};
    if (!vertices) {
      ComPtr<IDirect3DVertexBuffer9> buffer;
      UINT offset = 0;
      if (FAILED(device->GetStreamSource(0, &buffer, &offset, &stride)) || !buffer || stride < 12 || stride > 256) return false;
      D3DVERTEXBUFFER_DESC desc{};
      const uint64_t start = uint64_t(offset) + uint64_t(info.first_vertex) * stride;
      if (FAILED(buffer->GetDesc(&desc)) || start + count * stride > desc.Size) return false;
      void* mapped = nullptr;
      if (FAILED(buffer->Lock(UINT(start), count * stride, &mapped, 0))) return false;
      std::memcpy(copy.data(), mapped, count * stride);
      buffer->Unlock();
      vertices = copy.data();
    }
    if (stride < 12) return false;
    if (flat_clip) {
      *flat_clip = true;
      for (unsigned i = 0; i < count; ++i) {
        float z;
        std::memcpy(&z, static_cast<const uint8_t*>(vertices) + i * stride + 8, 4);
        if (!std::isfinite(z) || std::fabs(z) > 0.000001f) *flat_clip = false;
      }
    }
    float minx = 1e9f, miny = 1e9f, maxx = -1e9f, maxy = -1e9f;
    for (unsigned i = 0; i < count; ++i) {
      float p[4] = {0, 0, 0, 1};
      std::memcpy(p, static_cast<const uint8_t*>(vertices) + i * stride, 12);
      float q[4]{};
      for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c) q[r] += matrix.m[r][c] * p[c];
      if (std::fabs(q[3]) < 1e-6f) return false;
      const float x = q[0] / q[3], y = q[1] / q[3];
      if (std::fabs(std::fabs(x) - 1) > 0.03f || std::fabs(std::fabs(y) - 1) > 0.03f) return false;
      minx = std::min(minx, x);
      maxx = std::max(maxx, x);
      miny = std::min(miny, y);
      maxy = std::max(maxy, y);
    }
    return maxx - minx > 1.95f && maxy - miny > 1.95f;
  }
  bool Read(IDirect3DSurface9* source, unsigned width, unsigned height,
            const std::function<bool(const D3DLOCKED_RECT&)>& consume) {
    D3DSURFACE_DESC desc{};
    source->GetDesc(&desc);
    if (desc.Format != D3DFMT_A8R8G8B8 && desc.Format != D3DFMT_X8R8G8B8) {
      error = "The output must use a 32-bit BGRA render target.";
      return false;
    }
    D3DSURFACE_DESC old{};
    if (readback) readback->GetDesc(&old);
    if (!readback || old.Width != width || old.Height != height || old.Format != desc.Format) {
      readback.Reset();
      resolved.Reset();
      if (FAILED(device->CreateOffscreenPlainSurface(width, height, desc.Format, D3DPOOL_SYSTEMMEM, &readback,
                                                     nullptr))) {
        error = "Cannot create D3D9 readback surface.";
        return false;
      }
    }
    if (desc.MultiSampleType != D3DMULTISAMPLE_NONE || desc.Width != width || desc.Height != height) {
      if (!resolved && FAILED(device->CreateRenderTarget(width, height, desc.Format, D3DMULTISAMPLE_NONE, 0,
                                                         FALSE, &resolved, nullptr))) {
        error = "Cannot create output resolve surface.";
        return false;
      }
      if (FAILED(device->StretchRect(source, nullptr, resolved.Get(), nullptr, D3DTEXF_LINEAR))) {
        error = "Cannot resolve/scale the stereo output.";
        return false;
      }
      source = resolved.Get();
    }
    if (FAILED(device->GetRenderTargetData(source, readback.Get()))) {
      error = "D3D9 eye-image readback failed.";
      return false;
    }
    D3DLOCKED_RECT pixels{};
    if (FAILED(readback->LockRect(&pixels, nullptr, D3DLOCK_READONLY))) {
      error = "Cannot map D3D9 eye image.";
      return false;
    }
    const bool result = consume(pixels);
    readback->UnlockRect();
    return result;
  }
  bool Save(IDirect3DSurface9* surface, const std::wstring& file) {
    D3DSURFACE_DESC desc{};
    surface->GetDesc(&desc);
    return Read(surface, desc.Width, desc.Height, [&](const D3DLOCKED_RECT& pixels) {
      FILE* f = _wfopen(file.c_str(), L"wb");
      if (!f) {
        error = "Cannot save stereo preview.";
        return false;
      }
      BITMAPFILEHEADER header{};
      BITMAPINFOHEADER info{};
      header.bfType = 0x4d42;
      header.bfOffBits = sizeof(header) + sizeof(info);
      header.bfSize = header.bfOffBits + desc.Width * desc.Height * 4;
      info.biSize = sizeof(info);
      info.biWidth = LONG(desc.Width);
      info.biHeight = -LONG(desc.Height);
      info.biPlanes = 1;
      info.biBitCount = 32;
      info.biCompression = BI_RGB;
      std::fwrite(&header, 1, sizeof(header), f);
      std::fwrite(&info, 1, sizeof(info), f);
      for (unsigned y = 0; y < desc.Height; ++y)
        std::fwrite(static_cast<const uint8_t*>(pixels.pBits) + size_t(y) * pixels.Pitch, 1, desc.Width * 4,
                    f);
      std::fclose(f);
      return true;
    });
  }
};
// Explicitly destroyed on WM_DESTROY/reset. Do not tear down an OpenXR runtime under DLL loader lock.
std::unique_ptr<State>& state = *new std::unique_ptr<State>();
LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM w, LPARAM l) {
  WNDPROC previous = state ? state->previous_proc : nullptr;
  if (message == WM_DESTROY) state.reset();
  return previous ? CallWindowProcW(previous, window, message, w, l) : DefWindowProcW(window, message, w, l);
}
HRESULT STDMETHODCALLTYPE Clear(IDirect3DDevice9* dev, DWORD count, const D3DRECT* rects, DWORD flags,
                                D3DCOLOR colour, float z, DWORD stencil) {
  InternalScope scope;
  if (state && state->device == dev && state->StartFrame()) {
    Snapshot snapshot(dev);
    std::vector<D3DRECT> scaled;
    auto* pair = state->Colour(snapshot.target.Get());
    if (rects && pair) for (DWORD i = 0; i < count; ++i) {
      RECT input{rects[i].x1, rects[i].y1, rects[i].x2, rects[i].y2}, output{};
      const auto* r = MapRect(&input, snapshot.target.Get(), pair->surfaces[0].Get(), output);
      scaled.push_back({r->left, r->top, r->right, r->bottom});
    }
    for (unsigned eye = 0; eye < 2; ++eye) {
      if (!state->Bind(snapshot, eye) ||
          FAILED(original_clear(dev, count, scaled.empty() ? rects : scaled.data(), flags, colour, z, stencil))) {
        snapshot.Restore(dev);
        state->Fail("Cannot clear a stereo render target.");
        return original_clear(dev, count, rects, flags, colour, z, stencil);
      }
    }
    snapshot.Restore(dev);
    D3DSURFACE_DESC desc{};
    if ((flags & D3DCLEAR_TARGET) && !count && snapshot.target &&
        SUCCEEDED(snapshot.target->GetDesc(&desc)) && !snapshot.viewport.X && !snapshot.viewport.Y &&
        snapshot.viewport.Width == desc.Width && snapshot.viewport.Height == desc.Height)
      state->MarkTarget(snapshot.target.Get(), false, true);
  }
  return original_clear(dev, count, rects, flags, colour, z, stencil);
}
HRESULT STDMETHODCALLTYPE Stretch(IDirect3DDevice9* dev, IDirect3DSurface9* source, const RECT* sr,
                                  IDirect3DSurface9* target, const RECT* dr, D3DTEXTUREFILTERTYPE filter) {
  const auto result = original_stretch(dev, source, sr, target, dr, filter);
  if (FAILED(result) || internal_calls || !state || state->device != dev || state->failed ||
      !state->IsColourTarget(target))
    return result;
  InternalScope scope;
  if (!state->StartFrame()) return result;
  auto* pair = state->Colour(target);
  if (!pair) {
    state->Fail("Cannot duplicate a copied render target.");
    return result;
  }
  for (unsigned eye = 0; eye < 2; ++eye) {
    auto* mapped = state->ReadSurface(source, eye);
    RECT source_rect{}, dest_rect{};
    if (FAILED(original_stretch(dev, mapped, MapRect(sr, source, mapped, source_rect),
                                pair->surfaces[eye].Get(), MapRect(dr, target, pair->surfaces[eye].Get(), dest_rect),
                                filter))) {
      state->Fail("Cannot duplicate a stereo surface copy.");
      break;
    }
  }
  state->MarkTarget(target, state->Tracked(source), !dr);
  return result;
}
HRESULT STDMETHODCALLTYPE Fill(IDirect3DDevice9* dev, IDirect3DSurface9* target, const RECT* rect,
                               D3DCOLOR colour) {
  const auto result = original_fill(dev, target, rect, colour);
  if (FAILED(result) || internal_calls || !state || state->device != dev || state->failed ||
      !state->IsColourTarget(target))
    return result;
  InternalScope scope;
  if (!state->StartFrame()) return result;
  auto* pair = state->Colour(target);
  if (!pair) {
    state->Fail("Cannot duplicate a filled render target.");
    return result;
  }
  for (unsigned eye = 0; eye < 2; ++eye) {
    RECT mapped{};
    if (FAILED(original_fill(dev, pair->surfaces[eye].Get(), MapRect(rect, target, pair->surfaces[eye].Get(), mapped), colour))) {
      state->Fail("Cannot fill a stereo target.");
      break;
    }
  }
  if (!rect) state->MarkTarget(target, false, true);
  return result;
}
HRESULT STDMETHODCALLTYPE UpdateSurface(IDirect3DDevice9* dev, IDirect3DSurface9* source, const RECT* rect,
                                        IDirect3DSurface9* target, const POINT* point) {
  const auto result = original_update_surface(dev, source, rect, target, point);
  if (FAILED(result) || internal_calls || !state || state->device != dev || state->failed ||
      !state->IsColourTarget(target))
    return result;
  InternalScope scope;
  auto* pair = state->Colour(target);
  if (!pair) {
    state->Fail("Cannot duplicate an updated render target.");
    return result;
  }
  D3DSURFACE_DESC upload{};
  source->GetDesc(&upload);
  const LONG x = point ? point->x : 0, y = point ? point->y : 0;
  RECT changed{x, y, x + (rect ? rect->right - rect->left : LONG(upload.Width)),
                    y + (rect ? rect->bottom - rect->top : LONG(upload.Height))};
  for (unsigned eye = 0; eye < 2; ++eye) {
    RECT mapped{};
    if (FAILED(original_stretch(dev, target, &changed, pair->surfaces[eye].Get(),
                                MapRect(&changed, target, pair->surfaces[eye].Get(), mapped), D3DTEXF_LINEAR))) {
      state->Fail("Cannot update a stereo target.");
      break;
    }
  }
  D3DSURFACE_DESC source_desc{}, target_desc{};
  if (!rect && (!point || (!point->x && !point->y)) &&
      SUCCEEDED(source->GetDesc(&source_desc)) && SUCCEEDED(target->GetDesc(&target_desc)) &&
      source_desc.Width == target_desc.Width && source_desc.Height == target_desc.Height)
    state->MarkTarget(target, false, true);
  return result;
}
HRESULT STDMETHODCALLTYPE UpdateTexture(IDirect3DDevice9* dev, IDirect3DBaseTexture9* source,
                                        IDirect3DBaseTexture9* target) {
  const auto result = original_update_texture(dev, source, target);
  if (FAILED(result) || internal_calls || !state || state->device != dev || state->failed) return result;
  ComPtr<IDirect3DTexture9> texture;
  if (!target || FAILED(target->QueryInterface(IID_PPV_ARGS(&texture)))) return result;
  D3DSURFACE_DESC desc{};
  if (FAILED(texture->GetLevelDesc(0, &desc)) || !(desc.Usage & D3DUSAGE_RENDERTARGET)) return result;
  InternalScope scope;
  auto* pair = state->Texture(texture.Get());
  if (!pair) {
    state->Fail("Cannot duplicate an updated texture.");
    return result;
  }
  for (unsigned eye = 0; eye < 2; ++eye) {
    for (UINT level = 0; level < texture->GetLevelCount(); ++level) {
      ComPtr<IDirect3DSurface9> from, to;
      if (FAILED(texture->GetSurfaceLevel(level, &from)) ||
          FAILED(pair->textures[eye]->GetSurfaceLevel(level, &to)) ||
          FAILED(original_stretch(dev, from.Get(), nullptr, to.Get(), nullptr, D3DTEXF_LINEAR))) {
        state->Fail("Cannot update a stereo texture.");
        return result;
      }
    }
  }
  pair->tracked = false;  // UpdateTexture uploads the original system-memory texture.
  return result;
}
void Patch(IDirect3DDevice9* device, unsigned index, void* hook, void** original) {
  auto** table = *reinterpret_cast<void***>(device);
  DWORD protect;
  if (table[index] == hook) return;
  if (!VirtualProtect(&table[index], sizeof(void*), PAGE_READWRITE, &protect)) return;
  *original = table[index];
  table[index] = hook;
  VirtualProtect(&table[index], sizeof(void*), protect, &protect);
}
}  // namespace
bool OpenXRRequested() { return ReadConfig().mode == 2; }
bool ReadGamepad(GamepadState& result) {
  if (!state || state->failed || !state->bridge || !state->bridge->ReadGamepad(result)) return false;
  // Right-stick axes belong to VR placement; its Start button binding is preserved.
  result.right_x = result.right_y = 0;
  return true;
}
bool Enabled() { return state && !state->failed; }
void Install(IDirect3DDevice9* device, Logger logger) {
  if (state) return;
  const auto config = ReadConfig();
  if (!config.mode) return;
  auto candidate = std::make_unique<State>();
  candidate->device = device;
  candidate->log = logger;
  candidate->config = config;
  candidate->placement.distance = config.distance;
  D3DDEVICE_CREATION_PARAMETERS creation{};
  device->GetCreationParameters(&creation);
  candidate->window = creation.hFocusWindow;
  if (!std::isfinite(config.scale) || config.scale < 0.00001f || config.scale > 1 ||
      !std::isfinite(config.distance) || config.distance < 0.1f || config.distance > 20) {
    candidate->Fail("Invalid VR scale or distance.");
    return;
  }
  ComPtr<IDirect3DSurface9> buffer;
  D3DSURFACE_DESC desc{};
  if (FAILED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &buffer)) ||
      FAILED(buffer->GetDesc(&desc))) {
    candidate->Fail("Cannot inspect the game backbuffer.");
    return;
  }
  if (FAILED(device->GetDeviceCaps(&candidate->caps))) {
    candidate->Fail("Cannot inspect render-target limits."); return;
  }
  candidate->desktop_w = candidate->output_w = desc.Width;
  candidate->desktop_h = candidate->output_h = desc.Height;
  if (config.mode == 2) {
    candidate->bridge = std::make_unique<OpenXRBridge>();
    if (!candidate->bridge->Init(candidate->caps.MaxTextureWidth, candidate->caps.MaxTextureHeight,
                               logger, config.disabled_layers, candidate->error)) {
      candidate->Fail(candidate->error);
      return;
    }
    logger("[SG-VR] runtime: %s\n", candidate->bridge->RuntimeName().c_str());
    candidate->output_w = candidate->bridge->Width();
    candidate->output_h = candidate->bridge->Height();
  } else
    for (unsigned i = 0; i < 2; ++i) {
      auto& eye = candidate->eyes[i];
      const float yaw = (config.preview_turn_frame ? 0 : config.yaw) * 3.14159265358979323846f / 180;
      eye.eye.orientation = {0, std::sin(yaw / 2), 0, std::cos(yaw / 2)};
      const auto offset = stereo::Rotate(eye.eye.orientation, {i ? 0.032f : -0.032f, 0, 0});
      eye.eye.position = {offset.x + config.head_x, offset.y, offset.z};
      eye.left = -float(desc.Width) / 2 / desc.Height;
      eye.right = -eye.left;
      eye.up = 1;
      eye.down = -1;
    }
  state = std::move(candidate);
  logger("[SG-VR] eye targets %ux%u; intermediate render targets %ux per axis\n",
         state->output_w, state->output_h, config.render_scale);
  state->previous_proc = reinterpret_cast<WNDPROC>(
      SetWindowLongPtrW(state->window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&WindowProc)));
  Patch(device, 43, reinterpret_cast<void*>(&Clear), reinterpret_cast<void**>(&original_clear));
  Patch(device, 34, reinterpret_cast<void*>(&Stretch), reinterpret_cast<void**>(&original_stretch));
  Patch(device, 35, reinterpret_cast<void*>(&Fill), reinterpret_cast<void**>(&original_fill));
  Patch(device, 30, reinterpret_cast<void*>(&UpdateSurface),
        reinterpret_cast<void**>(&original_update_surface));
  Patch(device, 31, reinterpret_cast<void*>(&UpdateTexture),
        reinterpret_cast<void**>(&original_update_texture));
  logger("[SG-VR] %s, %ux%u, scale %.6f m/unit, forward %.2f m\n",
         config.mode == 2 ? "OpenXR CPU bridge" : "stereo preview", desc.Width, desc.Height, config.scale,
         config.distance);
}
void Projection(const D3DMATRIX& projection) {
  if (!state) return;
  auto matrix = FromD3DX(&projection.m[0][0]);
  if (std::fabs(matrix.m[0][0]) < 1e-6f || std::fabs(matrix.m[1][1]) < 1e-6f ||
      std::fabs(matrix.m[3][2] - 1) > 1e-5f) return;
  for (const auto& p : state->projections)
    if (std::memcmp(&p.projection, &matrix, sizeof(matrix)) == 0) return;
  Matrix inverse;
  if (!Inverse(matrix, inverse)) return;
  if (state->projections.size() < 32) {
    state->projections.push_back({matrix, inverse});
    state->log("[SG-VR] world projection: fx %.6f fy %.6f A %.7f B %.6f\n", matrix.m[0][0], matrix.m[1][1],
               matrix.m[2][2], matrix.m[2][3]);
  }
}
HRESULT Draw(IDirect3DDevice9* device, const DrawInfo& info, const std::function<HRESULT()>& original) {
  if (internal_calls) return original();
  if (!state || state->device != device || !state->StartFrame()) return original();
  InternalScope scope;
  Snapshot snapshot(device);
  ComPtr<IDirect3DSurface9> backbuffer;
  device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &backbuffer);
  const bool output = snapshot.target.Get() == backbuffer.Get();
  const bool world_shader = state->WorldShader();
  const bool clip_shader = state->current_shader == 0xc1a4387d || state->current_shader == 0x61303fae;
  bool flat_clip = false;
  const bool fullscreen = (world_shader || clip_shader) &&
      state->FullscreenQuad(info, clip_shader ? Matrix::Identity() : snapshot.position, clip_shader ? &flat_clip : nullptr);
  const bool scene_target = output || state->SceneTarget(snapshot.target.Get());
  // Work backwards through image-compositing targets, while material textures retain
  // their original authoring coordinates. This classification persists across frames.
  if (fullscreen && scene_target) state->SceneSources(snapshot);
  const bool tracked_source = state->TrackedSources(snapshot);
  const bool screen_plane = (fullscreen || (clip_shader && flat_clip)) && scene_target && !tracked_source;
  const State::ProjectionPair* projection = nullptr;
  if (world_shader && !fullscreen)
    for (const auto& candidate : state->projections)
      if (MatchesWorldProjection(snapshot.position, candidate.projection)) {
        // Negative-Y projections also build glyph/effect textures. Those must retain
        // their original coordinates; only their final on-screen draw is anchored.
        if (candidate.projection.m[1][1] < 0 && (!scene_target || tracked_source)) break;
        projection = &candidate;
        break;
      }
  if (projection && projection->projection.m[1][1] > 0) {
    state->active_camera = *projection;
    state->active_camera_valid = true;
  }
  // The grid-line ribbons arrive as NDC XYZ with implicit W=1. Their shader
  // bypasses c0 entirely; c0 still holds an unrelated previous object's matrix.
  // Recover homogeneous camera coordinates using the active scene projection.
  const bool projected_geometry = clip_shader && !fullscreen && !flat_clip && !tracked_source &&
      info.count > 0 && state->active_camera_valid;
  if (projected_geometry && !state->projected_grid_logged) {
    state->projected_grid_logged = true;
    state->log("[SG-VR] CPU-projected grid tracking active: shader %08x, %u primitives\n", state->current_shader, info.count);
  }
  const bool material_draw = projected_geometry ||
      (projection && projection->projection.m[1][1] > 0 && info.count > 2);
  if (material_draw)
    state->MaterialSources(snapshot);
  for (unsigned eye = 0; eye < 2; ++eye) {
    // The same RT can be a mesh material in one draw and a scene image in another.
    // Only mesh consumers use the untracked authoring copy; compositing remains per-eye.
    const bool effect_inputs = scene_target && tracked_source && (fullscreen || clip_shader);
    if (!state->Bind(snapshot, eye, material_draw, effect_inputs)) {
      snapshot.Restore(device);
      state->Fail("Cannot bind a stereo render pass.");
      return original();
    }
    if (projected_geometry) {
      if (!state->ScreenShader(snapshot)) {
        snapshot.Restore(device);
        state->Fail("Cannot track CPU-projected grid geometry.");
        return original();
      }
      const auto correction = EyeCorrection(state->active_camera.inverse, state->eyes[eye]);
      device->SetVertexShaderConstantF(0, &correction.m[0][0], 4);
    } else if (screen_plane) {
      if (!state->ScreenShader(snapshot)) {
        snapshot.Restore(device);
        state->Fail("Cannot track a screen-space effect shader.");
        return original();
      }
      const auto correction = HudCorrection(state->eyes[eye], float(state->desktop_w) / state->desktop_h);
      const auto position = clip_shader ? correction : Multiply(correction, snapshot.position);
      device->SetVertexShaderConstantF(0, &position.m[0][0], 4);
    } else if (projection) {
      const auto correction = projection->projection.m[1][1] < 0
          ? HudCorrection(state->eyes[eye], float(snapshot.viewport.Width) / snapshot.viewport.Height,
                          IsOverlayProjection(projection->projection) ? state->config.distance : 0)
          : EyeCorrection(projection->inverse, state->eyes[eye]);
      const auto position = Multiply(correction, snapshot.position);
      device->SetVertexShaderConstantF(0, &position.m[0][0], 4);
    }
    if (!state->ScalePoints(snapshot)) {
      snapshot.Restore(device);
      state->Fail("Cannot scale point sprites for the eye resolution.");
      return original();
    }
    const auto result = original();
    if (FAILED(result)) {
      snapshot.Restore(device);
      state->Fail("A stereo draw call failed.");
      return original();
    }
  }
  snapshot.Restore(device);
  // Image-processing passes carry already-corrected eye images forward. Applying
  // another HUD transform to those images would transform the scene twice.
  state->MarkTarget(snapshot.target.Get(), projection || projected_geometry || screen_plane || tracked_source);
  ++state->draws;
  if (projection || projected_geometry) ++state->transformed;
  if (screen_plane) ++state->screen_transforms;
  return original();
}
void Present(IDirect3DDevice9* device) {
  if (!state || state->device != device || state->failed) return;
  InternalScope scope;
  auto& s = *state;
  if (!s.begun) s.StartFrame();
  if (s.render) {
    ComPtr<IDirect3DSurface9> buffer;
    device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &buffer);
    auto* pair = s.Colour(buffer.Get());
    if (!pair) {
      s.Fail("Cannot find the stereo backbuffer.");
      return;
    }
    if (s.bridge) {
      for (unsigned eye = 0; eye < 2; ++eye)
        if (!s.Read(pair->surfaces[eye].Get(), s.bridge->Width(), s.bridge->Height(),
                    [&](const D3DLOCKED_RECT& pixels) {
                      return s.bridge->Upload(eye, pixels.pBits, unsigned(pixels.Pitch), s.error);
                    })) {
          s.Fail(s.error);
          return;
        }
    }
    D3DSURFACE_DESC desc{};
    buffer->GetDesc(&desc);
    for (unsigned eye = 0; eye < 2; ++eye) {
      RECT rect{LONG(desc.Width * eye / 2), 0, LONG(desc.Width * (eye + 1) / 2), LONG(desc.Height)};
      if (FAILED(
              device->StretchRect(pair->surfaces[eye].Get(), nullptr, buffer.Get(), &rect, D3DTEXF_LINEAR))) {
        s.Fail("Cannot draw the stereo mirror.");
        return;
      }
    }
    if (s.config.frames > 0 && s.frame + 1 >= unsigned(s.config.frames) && !s.config.capture.empty()) {
      s.log("[SG-VR] snapshot frame %u: %u draws, %u world transforms, %zu colour targets\n", s.frame,
            s.draws, s.transformed, s.surfaces.size());
      if (s.config.capture_targets) {
        unsigned index = 0;
        for (const auto& texture : s.textures) {
          wchar_t name[64];
          ComPtr<IDirect3DSurface9> mono, eye;
          texture.second.original->GetSurfaceLevel(0, &mono);
          texture.second.textures[0]->GetSurfaceLevel(0, &eye);
          swprintf_s(name, L"\\target-%02u-mono.bmp", index);
          s.Save(mono.Get(), s.config.capture + name);
          swprintf_s(name, L"\\target-%02u-eye.bmp", index);
          s.Save(eye.Get(), s.config.capture + name);
          s.log("[SG-VR] captured target %u: %p tracked %d material %d\n", index, texture.first,
                 texture.second.tracked, texture.second.material);
          ++index;
        }
      }
      if (!s.Save(pair->surfaces[0].Get(), s.config.capture + L"\\left.bmp") ||
          !s.Save(pair->surfaces[1].Get(), s.config.capture + L"\\right.bmp") ||
          !s.Save(buffer.Get(), s.config.capture + L"\\mirror.bmp")) {
        s.Fail(s.error);
        return;
      }
      PostMessageW(s.window, WM_CLOSE, 0, 0);
      s.config.frames = 0;
    }
  }
  if (s.bridge) {
    const bool f9 = (GetAsyncKeyState(VK_F9) & 0x8000) != 0;
    if (f9 && !s.f9) s.bridge->Recenter();
    s.f9 = f9;
    if (!s.bridge->End(s.error)) {
      s.Fail(s.error);
      return;
    }
  }
  if (s.frame % 300 == 0)
    s.log("[SG-VR] frame %u: %u draws, %u world transforms, %u tracked screen effects, %zu colour targets, %zu depth targets\n", s.frame,
          s.draws, s.transformed, s.screen_transforms, s.surfaces.size(), s.depths.size());
  ++s.frame;
  s.begun = false;
  s.draws = s.transformed = 0;
  s.screen_transforms = 0;
}
void BeforeReset(IDirect3DDevice9* device) {
  if (state && state->device == device) state.reset();
}
}  // namespace sgstereo
