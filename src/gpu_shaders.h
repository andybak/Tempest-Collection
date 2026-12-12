// Fragment shaders for SDL's GPU renderer in two forms: DXIL (Direct3D 12) and SPIR-V (Vulkan), both made by
// tools/build_shaders.py from src/shaders/*.frag.hlsl. Direct3D 12 comes first; Vulkan is the fallback for machines
// where Direct3D 12 can't start (Wine / Proton without a working vkd3d-proton: ARM handhelds, older Linux GPUs).
// TEMPEST_GPU=vulkan in the environment tries Vulkan first (tests; Linux / Deck comparisons).
#pragma once
#include <SDL3/SDL.h>
#include <cstring>
#include <string>

namespace gpushader {

struct Code {
  const unsigned char* dxil;
  size_t dxil_size;
  const unsigned char* spirv;
  size_t spirv_size;
};
// GPU_SHADER(ycc_fade) after including shaders/ycc_fade.dxil.h and shaders/ycc_fade.spirv.h.
#define GPU_SHADER(name) \
  (::gpushader::Code{k_##name##_dxil, sizeof(k_##name##_dxil), k_##name##_spirv, sizeof(k_##name##_spirv)})

// Fills code, size, format, entry point and stage (fragment) for the device's format. False (SDL error set) if the
// device takes neither.
inline bool Fill(SDL_GPUDevice* device, const Code& code, SDL_GPUShaderCreateInfo& info) {
  SDL_GPUShaderFormat formats = device ? SDL_GetGPUShaderFormats(device) : 0;
  if (formats & SDL_GPU_SHADERFORMAT_DXIL) {
    info.code = code.dxil, info.code_size = code.dxil_size, info.format = SDL_GPU_SHADERFORMAT_DXIL;
  } else if (formats & SDL_GPU_SHADERFORMAT_SPIRV) {
    info.code = code.spirv, info.code_size = code.spirv_size, info.format = SDL_GPU_SHADERFORMAT_SPIRV;
  } else {
    return SDL_SetError("the GPU device takes neither DXIL nor SPIR-V shaders (formats %X)", unsigned(formats));
  }
  info.entrypoint = "main";
  info.stage = SDL_GPU_SHADERSTAGE_FRAGMENT;
  return true;
}

inline bool Usable(SDL_GPUDevice* device) {
  return device && (SDL_GetGPUShaderFormats(device) & (SDL_GPU_SHADERFORMAT_DXIL | SDL_GPU_SHADERFORMAT_SPIRV));
}

// The GPU renderer for our shaders: Direct3D 12 (DXIL), else Vulkan (SPIR-V), else SDL's default renderer (no shader
// effects). name: a forced renderer from the environment (tests: "direct3d11", "software", ...; null = "gpu").
// failures: why the GPU renderer couldn't be made, for start-up messages / logs (empty when it was).
inline SDL_Renderer* CreateRenderer(SDL_Window* window, const char* name, std::string& failures) {
  failures.clear();
  auto make = [&](const char* renderer, bool dxil, bool spirv) -> SDL_Renderer* {
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_RENDERER_CREATE_WINDOW_POINTER, window);
    SDL_SetStringProperty(props, SDL_PROP_RENDERER_CREATE_NAME_STRING, renderer);
    if (dxil) SDL_SetBooleanProperty(props, SDL_PROP_RENDERER_CREATE_GPU_SHADERS_DXIL_BOOLEAN, true);
    if (spirv) SDL_SetBooleanProperty(props, SDL_PROP_RENDERER_CREATE_GPU_SHADERS_SPIRV_BOOLEAN, true);
    SDL_Renderer* r = SDL_CreateRendererWithProperties(props);
    SDL_DestroyProperties(props);
    if (!r) {
      const char* e = SDL_GetError();
      if (!failures.empty()) failures += "; ";
      failures += std::string("\"") + renderer + "\"" + (dxil ? " with DXIL" : spirv ? " with SPIR-V" : "") + ": " +
                  (e && *e ? e : "no SDL message");
    }
    return r;
  };
  if (name && std::strcmp(name, "gpu") != 0) {   // a forced non-GPU renderer: shader effects off
    if (SDL_Renderer* r = make(name, false, false)) return r;
  } else {
    const char* first = SDL_getenv("TEMPEST_GPU");
    bool vulkan_first = first && (SDL_strcasecmp(first, "vulkan") == 0 || SDL_strcasecmp(first, "spirv") == 0);
    for (int pass = 0; pass < 2; ++pass) {
      bool spirv = (pass == 0) == vulkan_first;
      if (SDL_Renderer* r = make("gpu", !spirv, spirv)) return r;
    }
  }
  return SDL_CreateRenderer(window, nullptr);
}

}  // namespace gpushader
