// crt.cpp - from Llamasoft on the ST (C:\LlamatronRecomp src/crt.cpp): the per-game looks and docs mode left out,
// the settings read with this project's settings::Num.
#include "crt.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>

#include "settings.h"
#include "crt_menu.h"
#include "gpu_shaders.h"

#define LOG(...) SDL_Log(__VA_ARGS__)

namespace crt {
namespace {

#include "shaders/crt.dxil.h"
#include "shaders/crt.spirv.h"
#include "shaders/glow.dxil.h"
#include "shaders/glow.spirv.h"
#include "shaders/psy_trail.dxil.h"
#include "shaders/psy_trail.spirv.h"
#include "shaders/psy_mix.dxil.h"
#include "shaders/psy_mix.spirv.h"
#include "shaders/scar.dxil.h"
#include "shaders/scar.spirv.h"
#include "shaders/m7.dxil.h"
#include "shaders/m7.spirv.h"

// The shader's cbuffer (six float4s, see crt.frag.hlsl).
struct Params {
  float src[4];
  float dst[4];
  float beam[4];    // scanline strength, beam width min, max, horizontal blur
  float glow[4];    // mask strength, mask bleed, halation, halation size
  float shape[4];   // curvature, 0, colour overflow, brightness
  float colour[4];  // saturation, contrast, temperature
};

SDL_GPUShader* g_shader = nullptr;
SDL_GPURenderState* g_state = nullptr;
SDL_GPUDevice* g_device = nullptr;
SDL_GPUShader* g_scar_shader = nullptr;
SDL_GPURenderState* g_scar_state = nullptr;
SDL_GPUShader* g_m7_shader = nullptr;
SDL_GPURenderState* g_m7_state = nullptr;
int g_mode = 0;  // 0 off, 1 CRT+, 2 CRT++ (setting crt)

Params g_params{};

// The halation's glow, rebuilt every frame (BuildGlow): the picture as linear light at 320 x 200 (level 0; from the
// remaster's 1280 x 800 through 640 x 400), then 160 x 100 ... 10 x 7, each a smooth blur of the one above. Levels
// 1-5 are bound to the shader. Float textures where the renderer has them (a faint tail in 8 bits would band).
constexpr int kLevels = 6;
constexpr int kLevelW[kLevels] = {320, 160, 80, 40, 20, 10}, kLevelH[kLevels] = {200, 100, 50, 25, 13, 7};
SDL_Texture* g_level[kLevels] = {};
SDL_Texture* g_mid = nullptr;  // 640 x 400
SDL_GPUSampler* g_sampler = nullptr;
SDL_GPUShader* g_lin_shader = nullptr;  // glow.frag.hlsl: level 0 drawn as linear light
SDL_GPURenderState* g_lin_state = nullptr;

// CRT++ (2026-11-05, owner: "lurid and overwhelming", after Minter's later games): every frame shown, the
// picture copied to 1280 x 800 (g_cur), the trails fed back (psy_trail: the last trail zoomed / turned about the
// centre, faded, tinted, this frame's bright parts on top; two textures in turn), then the picture with its
// colour bled and the trails screened over it (psy_mix -> g_out), which the CRT shader draws (glow and
// saturation boosted). Fades, zoom and colour turns are per second, so any refresh rate looks the same.
struct Psy {
  float length = 0.4f, trails = 0.9f, zoom = 0.25f, twist = 0, hue = 0.66f, tint = 0.3f, cycle = 0, threshold = 0.1f;
  float gain = 1, glow = 4, bleed = 0.5f, saturation = 1.3f, keep = 1;
} g_psy;
constexpr int kPsyW = 1280, kPsyH = 800;
SDL_Texture* g_cur = nullptr;
SDL_Texture* g_trail[2] = {};
SDL_Texture* g_out = nullptr;
int g_trail_at = 0;  // the newest trail
uint64_t g_psy_last = 0;
SDL_GPUShader* g_trail_shader = nullptr;
SDL_GPUShader* g_mix_shader = nullptr;
SDL_GPURenderState* g_trail_state = nullptr;
SDL_GPURenderState* g_mix_state = nullptr;
SDL_Texture* g_feed = nullptr;                    // DrawPicture's feed at 1280 x 800 (made on first use)
SDL_GPURenderState* g_feed_state = nullptr;       // psy_trail reading g_feed in place of g_cur

SDL_Texture* GlowTexture(SDL_Renderer* r, int w, int h) {
  SDL_Texture* t = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA64_FLOAT, SDL_TEXTUREACCESS_TARGET, w, h);
  if (!t) t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, w, h);
  if (t) SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR), SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE);
  return t;
}

void FreePsy() {
  for (SDL_Texture** t : {&g_cur, &g_trail[0], &g_trail[1], &g_out})
    if (*t) SDL_DestroyTexture(*t), *t = nullptr;
  if (g_trail_state) SDL_DestroyGPURenderState(g_trail_state), g_trail_state = nullptr;
  if (g_feed_state) SDL_DestroyGPURenderState(g_feed_state), g_feed_state = nullptr;
  if (g_feed) SDL_DestroyTexture(g_feed), g_feed = nullptr;
  if (g_mix_state) SDL_DestroyGPURenderState(g_mix_state), g_mix_state = nullptr;
  if (g_trail_shader) SDL_ReleaseGPUShader(g_device, g_trail_shader), g_trail_shader = nullptr;
  if (g_mix_shader) SDL_ReleaseGPUShader(g_device, g_mix_shader), g_mix_shader = nullptr;
}

void FreeGlow() {
  for (SDL_Texture*& t : g_level)
    if (t) SDL_DestroyTexture(t), t = nullptr;
  if (g_mid) SDL_DestroyTexture(g_mid), g_mid = nullptr;
  if (g_sampler) SDL_ReleaseGPUSampler(g_device, g_sampler), g_sampler = nullptr;
  if (g_lin_state) SDL_DestroyGPURenderState(g_lin_state), g_lin_state = nullptr;
  if (g_lin_shader) SDL_ReleaseGPUShader(g_device, g_lin_shader), g_lin_shader = nullptr;
}

bool MakeGlow(SDL_Renderer* r) {
  for (int i = 0; i < kLevels; ++i)
    if (!(g_level[i] = GlowTexture(r, kLevelW[i], kLevelH[i]))) return false;
  if (!(g_mid = GlowTexture(r, 640, 400))) return false;
  SDL_GPUSamplerCreateInfo si{};
  si.min_filter = si.mag_filter = SDL_GPU_FILTER_LINEAR;
  si.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
  si.address_mode_u = si.address_mode_v = si.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
  g_sampler = SDL_CreateGPUSampler(g_device, &si);
  if (!g_sampler) return false;
  SDL_GPUShaderCreateInfo info{};
  if (!gpushader::Fill(g_device, GPU_SHADER(glow), info)) return false;
  info.num_samplers = 1;
  if (!(g_lin_shader = SDL_CreateGPUShader(g_device, &info))) return false;
  SDL_GPURenderStateCreateInfo state{};
  state.fragment_shader = g_lin_shader;
  g_lin_state = SDL_CreateGPURenderState(r, &state);
  return g_lin_state != nullptr;
}

SDL_GPUTexture* GpuTexture(SDL_Texture* t) {
  return static_cast<SDL_GPUTexture*>(
      SDL_GetPointerProperty(SDL_GetTextureProperties(t), SDL_PROP_TEXTURE_GPU_TEXTURE_POINTER, nullptr));
}

// A fragment shader taking the drawn texture + g_cur (and uniforms), as a render state.
SDL_GPURenderState* PsyState(SDL_Renderer* r, const gpushader::Code& code, SDL_GPUShader** shader) {
  SDL_GPUShaderCreateInfo info{};
  if (!gpushader::Fill(g_device, code, info)) return nullptr;
  info.num_samplers = 2;
  info.num_uniform_buffers = 1;
  if (!(*shader = SDL_CreateGPUShader(g_device, &info))) return nullptr;
  SDL_GPUTextureSamplerBinding bind{GpuTexture(g_cur), g_sampler};
  SDL_GPURenderStateCreateInfo state{};
  state.fragment_shader = *shader;
  state.num_sampler_bindings = 1;
  state.sampler_bindings = &bind;
  return SDL_CreateGPURenderState(r, &state);
}

bool MakePsy(SDL_Renderer* r) {
  if (!(g_cur = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, kPsyW, kPsyH))) return false;
  SDL_SetTextureBlendMode(g_cur, SDL_BLENDMODE_NONE);
  for (SDL_Texture** t : {&g_trail[0], &g_trail[1], &g_out})
    if (!(*t = GlowTexture(r, kPsyW, kPsyH))) return false;
  g_trail_state = PsyState(r, GPU_SHADER(psy_trail), &g_trail_shader);
  g_mix_state = PsyState(r, GPU_SHADER(psy_mix), &g_mix_shader);
  return g_trail_state && g_mix_state;
}

// Draws `from` over the whole of the current target.
void Blit(SDL_Renderer* r, SDL_Texture* from) {
  SDL_RenderTexture(r, from, nullptr, nullptr);
}

void BuildGlow(SDL_Renderer* r, SDL_Texture* picture) {
  SDL_Texture* old_target = SDL_GetRenderTarget(r);
  int lw = 0, lh = 0;
  SDL_RendererLogicalPresentation mode = SDL_LOGICAL_PRESENTATION_DISABLED;
  SDL_GetRenderLogicalPresentation(r, &lw, &lh, &mode);
  SDL_ScaleMode scale = SDL_SCALEMODE_NEAREST;
  SDL_BlendMode blend = SDL_BLENDMODE_NONE;
  SDL_GetTextureScaleMode(picture, &scale);
  SDL_GetTextureBlendMode(picture, &blend);
  SDL_SetTextureScaleMode(picture, SDL_SCALEMODE_LINEAR);
  SDL_SetTextureBlendMode(picture, SDL_BLENDMODE_NONE);
  auto target = [r](SDL_Texture* t) {
    SDL_SetRenderTarget(r, t);
    SDL_SetRenderLogicalPresentation(r, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED);
  };
  float pw = 0, ph = 0;
  SDL_GetTextureSize(picture, &pw, &ph);
  SDL_Texture* from = picture;
  if (pw >= 1280) target(g_mid), Blit(r, picture), from = g_mid;  // 4x -> 2x: each bilinear tap a 2 x 2 average
  target(g_level[0]);
  SDL_SetGPURenderState(r, g_lin_state);  // as linear light from here on
  Blit(r, from);
  SDL_SetGPURenderState(r, nullptr);
  // Each level from the one above: four quarter-strength copies half a pixel apart, added (a smooth kernel).
  for (int i = 1; i < kLevels; ++i) {
    SDL_Texture* prev = g_level[i - 1];
    target(g_level[i]);
    SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
    SDL_RenderClear(r);
    SDL_SetTextureBlendMode(prev, SDL_BLENDMODE_ADD);
    SDL_SetTextureColorModFloat(prev, 0.25f, 0.25f, 0.25f);
    const float w = float(kLevelW[i]), h = float(kLevelH[i]);
    for (int k = 0; k < 4; ++k) {
      SDL_FRect d{(k & 1) ? 0.5f : -0.5f, (k & 2) ? 0.5f : -0.5f, w, h};
      SDL_RenderTexture(r, prev, nullptr, &d);
    }
    SDL_SetTextureColorModFloat(prev, 1, 1, 1);
    SDL_SetTextureBlendMode(prev, SDL_BLENDMODE_NONE);
  }
  SDL_SetRenderTarget(r, old_target);
  SDL_SetRenderLogicalPresentation(r, lw, lh, mode);
  SDL_SetTextureScaleMode(picture, scale);
  SDL_SetTextureBlendMode(picture, blend);
}

// CRT++: the picture through the trails and the bleed into g_out (see Psy).
void RunPsy(SDL_Renderer* r, SDL_Texture* picture, SDL_Texture* feed) {
  const uint64_t now = SDL_GetTicksNS();
  const float dt = g_psy_last ? std::clamp(float(double(now - g_psy_last) / 1e9), 0.0f, 0.1f) : 0.02f;
  g_psy_last = now;
  SDL_Texture* old_target = SDL_GetRenderTarget(r);
  int lw = 0, lh = 0;
  SDL_RendererLogicalPresentation mode = SDL_LOGICAL_PRESENTATION_DISABLED;
  SDL_GetRenderLogicalPresentation(r, &lw, &lh, &mode);
  auto target = [r](SDL_Texture* t) {
    SDL_SetRenderTarget(r, t);
    SDL_SetRenderLogicalPresentation(r, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED);
  };
  // the picture at 1280 x 800 (an ST-sized one in whole pixels)
  SDL_ScaleMode scale = SDL_SCALEMODE_NEAREST;
  SDL_BlendMode blend = SDL_BLENDMODE_NONE;
  SDL_GetTextureScaleMode(picture, &scale);
  SDL_GetTextureBlendMode(picture, &blend);
  float pw = 0, ph = 0;
  SDL_GetTextureSize(picture, &pw, &ph);
  SDL_SetTextureScaleMode(picture, pw >= kPsyW ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
  SDL_SetTextureBlendMode(picture, SDL_BLENDMODE_NONE);
  target(g_cur);
  Blit(r, picture);
  SDL_SetTextureScaleMode(picture, scale);
  SDL_SetTextureBlendMode(picture, blend);
  // the trails' own feed, if given (a render state reading g_feed, made the first time)
  SDL_GPURenderState* trail_state = g_trail_state;
  if (feed) {
    if (!g_feed && (g_feed = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, kPsyW, kPsyH)))
      SDL_SetTextureBlendMode(g_feed, SDL_BLENDMODE_NONE);
    if (g_feed && !g_feed_state) {
      SDL_GPUTextureSamplerBinding bind{GpuTexture(g_feed), g_sampler};
      SDL_GPURenderStateCreateInfo state{};
      state.fragment_shader = g_trail_shader;
      state.num_sampler_bindings = 1;
      state.sampler_bindings = &bind;
      g_feed_state = SDL_CreateGPURenderState(r, &state);
    }
    if (g_feed_state) {
      SDL_ScaleMode fs = SDL_SCALEMODE_LINEAR;
      SDL_BlendMode fb = SDL_BLENDMODE_NONE;
      SDL_GetTextureScaleMode(feed, &fs);
      SDL_GetTextureBlendMode(feed, &fb);
      SDL_SetTextureScaleMode(feed, SDL_SCALEMODE_LINEAR);
      SDL_SetTextureBlendMode(feed, SDL_BLENDMODE_NONE);
      target(g_feed);
      Blit(r, feed);
      SDL_SetTextureScaleMode(feed, fs);
      SDL_SetTextureBlendMode(feed, fb);
      trail_state = g_feed_state;
    }
  }

  const Psy& p = g_psy;
  struct {
    float move[4], tint[4], hue[4], weigh[4];
  } tu{};
  tu.move[0] = std::exp(-p.zoom * dt);
  tu.move[1] = p.twist * dt;
  tu.move[2] = p.length > 0 ? std::pow(0.5f, dt / p.length) : 0.0f;
  tu.move[3] = p.threshold;
  // the tint colour from its hue (fully saturated); its amount is given per 50 Hz frame
  const float h6 = p.hue * 6;
  auto chan = [h6](float o) { return std::clamp(std::fabs(std::fmod(h6 + o, 6.0f) - 3) - 1, 0.0f, 1.0f); };
  tu.tint[0] = chan(0), tu.tint[1] = chan(4), tu.tint[2] = chan(2);
  // How the trail's brightness is measured for the tint (owner 2026-11-07: the slider should only change the
  // colour). The tinted trail feeds back into itself, so with plain luminance a colour's own brightness was its gain:
  // green / cyan / yellow (> 1) grew to white within seconds, red / magenta barely faded. Weights w with
  // w . colour = the default blue's luminance (every colour fades as blue does) and w . white = 1 (a white flash as
  // bright in every colour): the luminance weights plus the smallest change across the colour (none at 0.66).
  {
    const float lw[3] = {0.3f, 0.59f, 0.11f};
    auto at = [](float h, float o) { return std::clamp(std::fabs(std::fmod(h * 6 + o, 6.0f) - 3) - 1, 0.0f, 1.0f); };
    const float b[3] = {at(0.66f, 0), at(0.66f, 4), at(0.66f, 2)};  // the colour at 0.66
    const float ref = lw[0] * b[0] + lw[1] * b[1] + lw[2] * b[2];
    const float* c = tu.tint;
    float lum = lw[0] * c[0] + lw[1] * c[1] + lw[2] * c[2], sum = c[0] + c[1] + c[2];
    float sq = c[0] * c[0] + c[1] * c[1] + c[2] * c[2], spread = sq - sum * sum / 3;
    float k = spread > 1e-4f ? (ref - lum) / spread : 0;
    for (int i = 0; i < 3; ++i) tu.weigh[i] = lw[i] + k * (c[i] - sum / 3);
  }
  tu.tint[3] = 1 - std::pow(1 - std::clamp(p.tint, 0.0f, 0.999f), dt * 50);
  const float turn = 6.2831853f * p.cycle * dt;
  tu.hue[0] = std::cos(turn), tu.hue[1] = std::sin(turn), tu.hue[2] = float(kPsyW) / kPsyH * 0.92f, tu.hue[3] = p.gain;
  SDL_Texture* prev = g_trail[g_trail_at];
  g_trail_at ^= 1;
  target(g_trail[g_trail_at]);
  SDL_SetGPURenderStateFragmentUniforms(trail_state, 0, &tu, sizeof(tu));
  SDL_SetGPURenderState(r, trail_state);
  Blit(r, prev);
  SDL_SetGPURenderState(r, nullptr);

  float mu[4] = {p.trails, p.bleed * 10.0f / kPsyW, p.keep, 0};
  target(g_out);
  SDL_SetGPURenderStateFragmentUniforms(g_mix_state, 0, mu, sizeof(mu));
  SDL_SetGPURenderState(r, g_mix_state);
  Blit(r, g_trail[g_trail_at]);
  SDL_SetGPURenderState(r, nullptr);
  SDL_SetRenderTarget(r, old_target);
  SDL_SetRenderLogicalPresentation(r, lw, lh, mode);
}

}  // namespace

SDL_Renderer* CreateRenderer(SDL_Window* window) {
  std::string failures;   // T2K_RENDERER: tests, another renderer (direct3d11, ...)
  SDL_Renderer* r = gpushader::CreateRenderer(window, SDL_getenv("T2K_RENDERER"), failures);
  if (!failures.empty()) LOG("crt: GPU renderer: %s", failures.c_str());
  if (r) LOG("renderer %s", SDL_GetRendererName(r));
  return r;
}

bool Init(SDL_Renderer* renderer) {
  g_device = SDL_GetGPURendererDevice(renderer);
  if (!g_device) return false;
  if (!gpushader::Usable(g_device)) {
    LOG("crt: the GPU device takes neither DXIL nor SPIR-V");
    return false;
  }
  LOG("crt: GPU driver %s", SDL_GetGPUDeviceDriver(g_device));
  SDL_GPUShaderCreateInfo info{};
  if (!gpushader::Fill(g_device, GPU_SHADER(crt), info)) return false;
  info.num_samplers = 1 + (kLevels - 1);
  info.num_uniform_buffers = 1;
  g_shader = SDL_CreateGPUShader(g_device, &info);
  if (!g_shader) {
    LOG("crt: shader: %s", SDL_GetError());
    return false;
  }
  if (!MakeGlow(renderer)) {
    LOG("crt: glow textures: %s", SDL_GetError());
    FreeGlow();
    SDL_ReleaseGPUShader(g_device, g_shader), g_shader = nullptr;
    return false;
  }
  if (!MakePsy(renderer)) {
    LOG("crt: CRT++ unavailable: %s", SDL_GetError());
    FreePsy();
  }
  SDL_GPUTextureSamplerBinding bind[kLevels - 1];
  for (int i = 1; i < kLevels; ++i) {
    bind[i - 1].texture = static_cast<SDL_GPUTexture*>(
        SDL_GetPointerProperty(SDL_GetTextureProperties(g_level[i]), SDL_PROP_TEXTURE_GPU_TEXTURE_POINTER, nullptr));
    bind[i - 1].sampler = g_sampler;
  }
  SDL_GPURenderStateCreateInfo state{};
  state.fragment_shader = g_shader;
  state.num_sampler_bindings = kLevels - 1;
  state.sampler_bindings = bind;
  g_state = SDL_CreateGPURenderState(renderer, &state);
  if (!g_state) {
    LOG("crt: render state: %s", SDL_GetError());
    FreeGlow();
    SDL_ReleaseGPUShader(g_device, g_shader), g_shader = nullptr;
    return false;
  }
  LOG("crt: glow levels %s", SDL_GetTextureProperties(g_level[1]) &&
                                     SDL_GetNumberProperty(SDL_GetTextureProperties(g_level[1]),
                                                           SDL_PROP_TEXTURE_FORMAT_NUMBER, 0) == SDL_PIXELFORMAT_RGBA64_FLOAT
                                 ? "in float"
                                 : "in 8 bits");
  {
    SDL_GPUShaderCreateInfo si{};
    si.num_samplers = 1;
    si.num_uniform_buffers = 1;
    if (gpushader::Fill(g_device, GPU_SHADER(scar), si) && (g_scar_shader = SDL_CreateGPUShader(g_device, &si))) {
      SDL_GPURenderStateCreateInfo st{};
      st.fragment_shader = g_scar_shader;
      g_scar_state = SDL_CreateGPURenderState(renderer, &st);
    }
    if (!g_scar_state) LOG("scar shader: %s", SDL_GetError());
    si.num_uniform_buffers = 0;
    if (gpushader::Fill(g_device, GPU_SHADER(m7), si) && (g_m7_shader = SDL_CreateGPUShader(g_device, &si))) {
      SDL_GPURenderStateCreateInfo st{};
      st.fragment_shader = g_m7_shader;
      g_m7_state = SDL_CreateGPURenderState(renderer, &st);
    }
    if (!g_m7_state) LOG("m7 shader: %s", SDL_GetError());
  }
  LoadSettings();
  LOG("crt shader ready, %s", g_mode == 2 ? "CRT++" : g_mode ? "on" : "off");
  return true;
}

void Shutdown() {
  if (g_scar_state) SDL_DestroyGPURenderState(g_scar_state), g_scar_state = nullptr;
  if (g_m7_state) SDL_DestroyGPURenderState(g_m7_state), g_m7_state = nullptr;
  if (g_m7_shader) SDL_ReleaseGPUShader(g_device, g_m7_shader), g_m7_shader = nullptr;
  if (g_scar_shader) SDL_ReleaseGPUShader(g_device, g_scar_shader), g_scar_shader = nullptr;
  if (g_state) SDL_DestroyGPURenderState(g_state), g_state = nullptr;
  FreePsy();
  FreeGlow();
  if (g_shader) SDL_ReleaseGPUShader(g_device, g_shader), g_shader = nullptr;
}

bool Available() { return g_state != nullptr; }

SDL_GPURenderState* M7State() { return g_m7_state; }

void DrawScar(SDL_Renderer* r, SDL_Texture* src, const float corners[4][2], int ww, int wh, float dim,
              const Melt* melt) {
  SDL_Vertex v[4];
  const float px[4] = {0, float(ww), 0, float(ww)}, py[4] = {0, 0, float(wh), float(wh)};
  for (int k = 0; k < 4; ++k) v[k] = SDL_Vertex{{px[k], py[k]}, {1, 1, 1, 1}, {corners[k][0] / ww, corners[k][1] / wh}};
  const int idx[6] = {0, 1, 2, 1, 3, 2};
  SDL_SetTextureBlendMode(src, SDL_BLENDMODE_NONE);
  SDL_SetTextureScaleMode(src, SDL_SCALEMODE_LINEAR);
  if (g_scar_state) {
    float u[12] = {dim, 0, 0, 0, 1.0f / ww, 1.0f / wh, 0, float(ww) / float(wh), 0, 0, 0, 0};
    if (melt) {
      u[1] = melt->wobble, u[2] = melt->blob, u[3] = float(melt->step % 997), u[6] = melt->drip;
      u[8] = melt->spin, u[9] = melt->mosaic, u[10] = melt->cell;
    }
    SDL_SetGPURenderStateFragmentUniforms(g_scar_state, 0, u, sizeof(u));
    SDL_SetGPURenderState(r, g_scar_state);
  }
  SDL_RenderGeometry(r, src, v, 4, idx, 6);
  if (g_scar_state) SDL_SetGPURenderState(r, nullptr);
}
int g_mode_default = 2, g_mode_max = 2;
void SetModeDefault(int def, int max_mode) {
  g_mode_default = def;
  g_mode_max = max_mode;
}
int Mode() { return !g_state ? 0 : g_mode == 2 && !g_mix_state ? 1 : g_mode; }

// Defaults: the owner's tuning on the ST (crt.cpp defaults version 4; CRT++ version 1, the shared values).
void LoadSettings() { LoadSettings("crt", g_mode_default); }
void LoadSettings(const char* mode_key, int def) {
  auto get = [](const char* key, double def) { return float(settings::Num(key, crt_menu::Default(key, def))); };
  g_mode = std::clamp(int(settings::Num(mode_key, def)), 0, g_mode_max);
  Params& p = g_params;
  p.beam[0] = get("crt_scanlines", 0.45);
  p.beam[1] = get("crt_beam_min", 0.35);
  p.beam[2] = get("crt_beam_max", 1.0);
  p.beam[3] = get("crt_blur", 0.4);
  p.glow[0] = get("crt_mask", 0.35);
  p.glow[1] = get("crt_mask_bleed", 0.5);
  p.glow[2] = get("crt_halation", 0.04);
  p.glow[3] = get("crt_halation_size", 0.98);
  p.shape[0] = get("crt_curvature", 0.02);
  p.shape[2] = get("crt_overflow", 0.85);
  p.shape[3] = get("crt_brightness", 0.01);
  p.colour[0] = get("crt_saturation", 0.95);
  p.colour[1] = get("crt_contrast", 0.35);
  p.colour[2] = get("crt_temperature", 0.3);
  Psy& q = g_psy;
  q.length = get("crt_psy_length", 0.4);
  q.trails = get("crt_psy_trails", 0.9);
  q.zoom = get("crt_psy_zoom", 0.25);
  q.twist = get("crt_psy_twist", 0);
  q.hue = get("crt_psy_hue", 0.66);
  q.tint = get("crt_psy_tint", 0.3);
  q.cycle = get("crt_psy_cycle", 0);
  q.threshold = get("crt_psy_threshold", 0.1);
  q.gain = get("crt_psy_gain", 1);
  q.glow = get("crt_psy_glow", 4);
  q.bleed = get("crt_psy_bleed", 0.5);
  q.saturation = get("crt_psy_saturation", 1.3);
  q.keep = get("crt_psy_keep", 1);
}

void DrawPicture(SDL_Renderer* renderer, SDL_Texture* texture, const SDL_FRect& view, float src_w, float src_h,
                 SDL_Texture* feed) {
  if (!Mode()) {
    SDL_RenderTexture(renderer, texture, nullptr, &view);
    return;
  }
  SDL_FRect out{};  // the picture's size on the screen, in pixels
  SDL_GetRenderLogicalPresentationRect(renderer, &out);
  if (out.w <= 0 || out.h <= 0) {   // no logical presentation: the whole output
    int ow = 0, oh = 0;
    SDL_GetCurrentRenderOutputSize(renderer, &ow, &oh);
    out = {0, 0, float(ow), float(oh)};
  }
  float tw = 0, th = 0;
  SDL_GetTextureSize(texture, &tw, &th);
  const bool psy = Mode() == 2;
  if (psy) {
    // the trails and the bleed into g_out, which the CRT draws as a supersampled picture of the ST's size
    if (src_w <= 0 || src_h <= 0) src_w = tw, src_h = th;
    RunPsy(renderer, texture, feed);
    texture = g_out, tw = kPsyW, th = kPsyH;
  }
  Params& p0 = g_params;
  p0.colour[3] = 0;
  if (src_w > 0 && src_h > 0 && (src_w != tw || src_h != th)) tw = src_w, th = src_h, p0.colour[3] = 1;
  Params& p = g_params;
  p.src[0] = tw, p.src[1] = th, p.src[2] = 1 / tw, p.src[3] = 1 / th;
  p.dst[0] = out.w, p.dst[1] = out.h;
  Params sent = p;
  if (psy) sent.glow[2] *= g_psy.glow, sent.colour[0] *= g_psy.saturation;
  if (sent.glow[2] > 0) BuildGlow(renderer, texture);
  SDL_SetGPURenderStateFragmentUniforms(g_state, 0, &sent, sizeof(sent));
  SDL_SetGPURenderState(renderer, g_state);
  SDL_RenderTexture(renderer, texture, nullptr, &view);
  SDL_SetGPURenderState(renderer, nullptr);
}

}  // namespace crt
