// OpenXR presentation and controller actions; emulation/audio stay in the desktop loop.
#include "t2k_vr.h"
#include "remaster.h"
#include "stereo_draw.h"
#include "menu.h"
#include "t2k_vr_gamepad.h"
#include <array>
#include <cstdio>
#include <cstring>
#include <vector>

#if defined(TEMPEST_OPENXR)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <wrl/client.h>
#define XR_USE_PLATFORM_WIN32
#define XR_USE_GRAPHICS_API_D3D11
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include "t2k_xr_input.h"
using Microsoft::WRL::ComPtr;
#endif

namespace t2kvr {
struct Presenter::Impl {
  SDL_Renderer* renderer = nullptr;
  Options options;
  struct Eye {
    SDL_Texture* target = nullptr;
    int width = 1024, height = 1024;
    stereo::View view;
#if defined(TEMPEST_OPENXR)
    XrSwapchain swapchain = XR_NULL_HANDLE;
    std::vector<XrSwapchainImageD3D11KHR> images;
    XrView xr_view{XR_TYPE_VIEW};
#endif
  };
  std::array<Eye, 2> eyes;
  SDL_Texture* ui = nullptr;
  int ui_w = 0, ui_h = 0;
  bool recenter = true, begun = false, render = false;
  stereo::Pose anchor;
#if defined(TEMPEST_OPENXR)
  XrInstance instance = XR_NULL_HANDLE;
  XrSystemId system = XR_NULL_SYSTEM_ID;
  XrSession session = XR_NULL_HANDLE;
  XrSpace space = XR_NULL_HANDLE, head_space = XR_NULL_HANDLE;
  XrSessionState state = XR_SESSION_STATE_UNKNOWN;
  XrFrameState frame{XR_TYPE_FRAME_STATE};
  bool running = false;
  std::unique_ptr<XRInput> input;
  ComPtr<ID3D11Device> device;
  ComPtr<ID3D11DeviceContext> context;

  bool Check(XrResult result, const char* operation, std::string& error) {
    if (XR_SUCCEEDED(result))
      return true;
    char text[XR_MAX_RESULT_STRING_SIZE]{};
    if (instance)
      xrResultToString(instance, result, text);
    error = std::string(operation) + ": " + (text[0] ? text : std::to_string(result));
    std::fprintf(stderr, "[T2K-VR] %s\n", error.c_str());
    return false;
  }
  static stereo::Pose Pose(const XrPosef& p) {
    return {{p.orientation.x, p.orientation.y, p.orientation.z, p.orientation.w},
            {p.position.x, p.position.y, p.position.z}};
  }
  bool InitXR(std::string& error) {
    uint32_t count = 0;
    if (!Check(xrEnumerateInstanceExtensionProperties(nullptr, 0, &count, nullptr), "enumerate extensions",
               error))
      return false;
    std::vector<XrExtensionProperties> extensions(count, {XR_TYPE_EXTENSION_PROPERTIES});
    if (!Check(xrEnumerateInstanceExtensionProperties(nullptr, count, &count, extensions.data()),
               "read extensions", error))
      return false;
    bool d3d11 = false;
    for (const auto& ext : extensions)
      if (std::strcmp(ext.extensionName, XR_KHR_D3D11_ENABLE_EXTENSION_NAME) == 0)
        d3d11 = true;
    if (!d3d11) {
      error = "The active OpenXR runtime does not expose XR_KHR_D3D11_enable.";
      return false;
    }
    const char* names[] = {XR_KHR_D3D11_ENABLE_EXTENSION_NAME};
    XrInstanceCreateInfo create{XR_TYPE_INSTANCE_CREATE_INFO};
    std::strcpy(create.applicationInfo.applicationName, "Tempest 2000 VR");
    std::strcpy(create.applicationInfo.engineName, "Tempest Collection");
    create.applicationInfo.apiVersion = XR_MAKE_VERSION(1, 0, 0);
    create.enabledExtensionCount = 1;
    create.enabledExtensionNames = names;
    if (!Check(xrCreateInstance(&create, &instance), "create instance", error))
      return false;
    XrInstanceProperties properties{XR_TYPE_INSTANCE_PROPERTIES};
    xrGetInstanceProperties(instance, &properties);
    std::fprintf(stderr, "[T2K-VR] OpenXR runtime: %s\n", properties.runtimeName);
    XrSystemGetInfo get_system{XR_TYPE_SYSTEM_GET_INFO};
    get_system.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    if (!Check(xrGetSystem(instance, &get_system, &system), "find headset", error))
      return false;
    PFN_xrGetD3D11GraphicsRequirementsKHR requirements_fn = nullptr;
    if (!Check(xrGetInstanceProcAddr(instance, "xrGetD3D11GraphicsRequirementsKHR",
                                     reinterpret_cast<PFN_xrVoidFunction*>(&requirements_fn)),
               "get graphics requirements", error))
      return false;
    XrGraphicsRequirementsD3D11KHR requirements{XR_TYPE_GRAPHICS_REQUIREMENTS_D3D11_KHR};
    if (!Check(requirements_fn(instance, system, &requirements), "D3D11 requirements", error))
      return false;
    device = static_cast<ID3D11Device*>(SDL_GetPointerProperty(
        SDL_GetRendererProperties(renderer), SDL_PROP_RENDERER_D3D11_DEVICE_POINTER, nullptr));
    if (!device) {
      error = "OpenXR requires the SDL direct3d11 renderer.";
      return false;
    }
    ComPtr<IDXGIDevice> dxgi;
    ComPtr<IDXGIAdapter> adapter;
    DXGI_ADAPTER_DESC description{};
    if (FAILED(device.As(&dxgi)) || FAILED(dxgi->GetAdapter(&adapter)) ||
        FAILED(adapter->GetDesc(&description))) {
      error = "Cannot identify the SDL renderer's graphics adapter.";
      return false;
    }
    if (std::memcmp(&description.AdapterLuid, &requirements.adapterLuid, sizeof(LUID)) != 0 ||
        device->GetFeatureLevel() < requirements.minFeatureLevel) {
      error = "The OpenXR runtime and SDL must use the same GPU, with the required D3D11 feature level.";
      return false;
    }
    device->GetImmediateContext(&context);
    XrGraphicsBindingD3D11KHR binding{XR_TYPE_GRAPHICS_BINDING_D3D11_KHR};
    binding.device = device.Get();
    XrSessionCreateInfo session_create{XR_TYPE_SESSION_CREATE_INFO};
    session_create.next = &binding;
    session_create.systemId = system;
    if (!Check(xrCreateSession(instance, &session_create, &session), "create session", error))
      return false;
    input = std::make_unique<XRInput>();
    if (!input->Init(instance, session, error)) return false;
    XrReferenceSpaceCreateInfo reference{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
    reference.poseInReferenceSpace.orientation.w = 1;
    reference.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
    if (!Check(xrCreateReferenceSpace(session, &reference, &space), "create local space", error))
      return false;
    reference.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW;
    if (!Check(xrCreateReferenceSpace(session, &reference, &head_space), "create head space", error))
      return false;
    if (!Check(xrEnumerateViewConfigurationViews(instance, system, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO,
                                                 0, &count, nullptr),
               "enumerate stereo views", error))
      return false;
    if (count != 2) {
      error = "The runtime must provide two primary stereo views.";
      return false;
    }
    std::vector<XrViewConfigurationView> configs(count, {XR_TYPE_VIEW_CONFIGURATION_VIEW});
    if (!Check(xrEnumerateViewConfigurationViews(instance, system, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO,
                                                 count, &count, configs.data()),
               "read stereo views", error))
      return false;
    if (!Check(xrEnumerateSwapchainFormats(session, 0, &count, nullptr), "enumerate formats", error))
      return false;
    std::vector<int64_t> formats(count);
    if (!Check(xrEnumerateSwapchainFormats(session, count, &count, formats.data()), "read formats", error))
      return false;
    int64_t format = 0;
    for (auto preferred : {DXGI_FORMAT_B8G8R8A8_UNORM_SRGB, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB})
      if (std::find(formats.begin(), formats.end(), preferred) != formats.end()) {
        format = preferred;
        break;
      }
    if (!format) {
      error = "The runtime must support an RGBA8 or BGRA8 sRGB swapchain.";
      return false;
    }
    for (size_t i = 0; i < eyes.size(); ++i) {
      auto& eye = eyes[i];
      eye.width = int(configs[i].recommendedImageRectWidth);
      eye.height = int(configs[i].recommendedImageRectHeight);
      XrSwapchainCreateInfo swap{XR_TYPE_SWAPCHAIN_CREATE_INFO};
      swap.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT;
      swap.format = format;
      swap.sampleCount = 1;
      swap.width = eye.width;
      swap.height = eye.height;
      swap.faceCount = 1;
      swap.arraySize = 1;
      swap.mipCount = 1;
      if (!Check(xrCreateSwapchain(session, &swap, &eye.swapchain), "create eye swapchain", error))
        return false;
      if (!Check(xrEnumerateSwapchainImages(eye.swapchain, 0, &count, nullptr), "enumerate eye images",
                 error))
        return false;
      eye.images.resize(count, {XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR});
      if (!Check(xrEnumerateSwapchainImages(eye.swapchain, count, &count,
                                            reinterpret_cast<XrSwapchainImageBaseHeader*>(eye.images.data())),
                 "read eye images", error))
        return false;
      eye.target = SDL_CreateTexture(
          renderer,
          format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB ? SDL_PIXELFORMAT_ARGB8888 : SDL_PIXELFORMAT_ABGR8888,
          SDL_TEXTUREACCESS_TARGET, eye.width, eye.height);
      if (!eye.target) {
        error = SDL_GetError();
        return false;
      }
      SDL_SetTextureBlendMode(eye.target, SDL_BLENDMODE_NONE);
    }
    return true;
  }

  bool BeginXR(bool& quit, std::string& error) {
    XrEventDataBuffer event{XR_TYPE_EVENT_DATA_BUFFER};
    XrResult result;
    while ((result = xrPollEvent(instance, &event)) == XR_SUCCESS) {
      if (event.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
        const auto& changed = *reinterpret_cast<XrEventDataSessionStateChanged*>(&event);
        state = changed.state;
        std::fprintf(stderr, "[T2K-VR] session state %d\n", int(state));
        if (state == XR_SESSION_STATE_READY) {
          XrSessionBeginInfo begin{XR_TYPE_SESSION_BEGIN_INFO};
          begin.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
          if (!Check(xrBeginSession(session, &begin), "begin session", error))
            return false;
          running = true;
        } else if (state == XR_SESSION_STATE_STOPPING) {
          if (!Check(xrEndSession(session), "end session", error))
            return false;
          running = false;
        } else if (state == XR_SESSION_STATE_EXITING || state == XR_SESSION_STATE_LOSS_PENDING)
          quit = true;
      } else if (event.type == XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING)
        quit = true;
      else if (event.type == XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING)
        recenter = true;
      event = {XR_TYPE_EVENT_DATA_BUFFER};
    }
    if (result != XR_EVENT_UNAVAILABLE && !Check(result, "poll events", error))
      return false;
    if (!running || quit) {
      SDL_Delay(20);
      return true;
    }
    XrFrameWaitInfo wait{XR_TYPE_FRAME_WAIT_INFO};
    frame = {XR_TYPE_FRAME_STATE};
    if (!Check(xrWaitFrame(session, &wait, &frame), "wait frame", error))
      return false;
    XrFrameBeginInfo begin{XR_TYPE_FRAME_BEGIN_INFO};
    if (!Check(xrBeginFrame(session, &begin), "begin frame", error))
      return false;
    begun = true;
    render = frame.shouldRender;
    XrViewLocateInfo locate{XR_TYPE_VIEW_LOCATE_INFO};
    locate.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
    locate.displayTime = frame.predictedDisplayTime;
    locate.space = space;
    XrViewState view_state{XR_TYPE_VIEW_STATE};
    uint32_t count = 0;
    std::array<XrView, 2> views{{{XR_TYPE_VIEW}, {XR_TYPE_VIEW}}};
    if (!Check(xrLocateViews(session, &locate, &view_state, 2, &count, views.data()), "locate eyes", error))
      return false;
    const auto valid = XR_VIEW_STATE_ORIENTATION_VALID_BIT | XR_VIEW_STATE_POSITION_VALID_BIT;
    render = render && count == 2 && (view_state.viewStateFlags & valid) == valid;
    if (!render)
      return true;
    if (recenter) {
      XrSpaceLocation head{XR_TYPE_SPACE_LOCATION};
      if (!Check(xrLocateSpace(head_space, space, frame.predictedDisplayTime, &head), "locate head", error))
        return false;
      const auto flags = XR_SPACE_LOCATION_ORIENTATION_VALID_BIT | XR_SPACE_LOCATION_POSITION_VALID_BIT;
      if ((head.locationFlags & flags) != flags) {
        render = false;
        return true;
      }
      anchor = Pose(head.pose);
      // Keep the scene level: recenter position and yaw, preserving the viewer's pitch and roll.
      auto q = anchor.orientation;
      float yaw = std::atan2(2 * (q.w * q.y + q.x * q.z), 1 - 2 * (q.y * q.y + q.x * q.x));
      anchor.orientation = {0, std::sin(yaw / 2), 0, std::cos(yaw / 2)};
      recenter = false;
    }
    for (size_t i = 0; i < eyes.size(); ++i) {
      auto& eye = eyes[i];
      eye.xr_view = views[i];
      eye.view.eye = stereo::Relative(anchor, Pose(views[i].pose));
      eye.view.left = std::tan(views[i].fov.angleLeft);
      eye.view.right = std::tan(views[i].fov.angleRight);
      eye.view.up = std::tan(views[i].fov.angleUp);
      eye.view.down = std::tan(views[i].fov.angleDown);
    }
    return true;
  }
  bool EndXR(std::string& error) {
    if (!begun)
      return true;
    std::array<XrCompositionLayerProjectionView, 2> views;
    for (size_t i = 0; i < eyes.size(); ++i) {
      views[i] = {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW};
      views[i].pose = eyes[i].xr_view.pose;
      views[i].fov = eyes[i].xr_view.fov;
      views[i].subImage.swapchain = eyes[i].swapchain;
      views[i].subImage.imageRect.extent = {eyes[i].width, eyes[i].height};
    }
    XrCompositionLayerProjection layer{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
    layer.space = space;
    layer.viewCount = 2;
    layer.views = views.data();
    const XrCompositionLayerBaseHeader* layers[] = {
        reinterpret_cast<const XrCompositionLayerBaseHeader*>(&layer)};
    XrFrameEndInfo end{XR_TYPE_FRAME_END_INFO};
    end.displayTime = frame.predictedDisplayTime;
    end.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    end.layerCount = render ? 1 : 0;
    end.layers = render ? layers : nullptr;
    begun = false;
    return Check(xrEndFrame(session, &end), "end frame", error);
  }
#endif
  ~Impl() {
#if defined(TEMPEST_OPENXR)
    if (begun) {
      render = false;
      std::string error;
      EndXR(error);
    }
    if (head_space)
      xrDestroySpace(head_space);
    if (space)
      xrDestroySpace(space);
    for (auto& eye : eyes)
      if (eye.swapchain)
        xrDestroySwapchain(eye.swapchain);
    if (session)
      xrDestroySession(session);
    input.reset();
    if (instance)
      xrDestroyInstance(instance);
#endif
    for (auto& eye : eyes)
      if (eye.target)
        SDL_DestroyTexture(eye.target);
    if (ui)
      SDL_DestroyTexture(ui);
  }
};

Presenter::Presenter() = default;
Presenter::~Presenter() = default;
bool Presenter::Init(SDL_Renderer* renderer, const Options& options, std::string& error) {
  impl_ = std::make_unique<Impl>();
  auto& p = *impl_;
  p.renderer = renderer;
  p.options = options;
  if (options.preview) {
    for (size_t i = 0; i < p.eyes.size(); ++i) {
      auto& eye = p.eyes[i];
      eye.view.eye.position.x = i ? 0.032f : -0.032f;
      eye.target = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, eye.width,
                                     eye.height);
      if (!eye.target) {
        error = SDL_GetError();
        return false;
      }
      SDL_SetTextureBlendMode(eye.target, SDL_BLENDMODE_NONE);
    }
    std::fprintf(stderr, "[T2K-VR] stereo preview, 64 mm IPD\n");
    return true;
  }
#if defined(TEMPEST_OPENXR)
  return p.InitXR(error);
#else
  error = "This build has no OpenXR support. Configure with -DTEMPEST_OPENXR=ON, or use --vr-preview.";
  return false;
#endif
}
void Presenter::Recenter() {
  if (impl_)
    impl_->recenter = true;
}
bool Presenter::Focused() const {
  if (!impl_)
    return false;
  if (impl_->options.preview)
    return true;
#if defined(TEMPEST_OPENXR)
  return impl_->state == XR_SESSION_STATE_FOCUSED && impl_->render;
#else
  return false;
#endif
}
SDL_Gamepad* Presenter::Gamepad() const {
#if defined(TEMPEST_OPENXR)
  return impl_ && impl_->input ? impl_->input->Pad() : nullptr;
#else
  return nullptr;
#endif
}
bool Presenter::OwnsInputEvent(const SDL_Event& event) const {
  return Controller::OwnsEvent(Gamepad(), event);
}
bool Presenter::Begin(bool& quit, std::string& error) {
  auto& p = *impl_;
  p.begun = p.render = false;
  if (p.options.preview) {
    p.begun = p.render = true;
    return true;
  }
#if defined(TEMPEST_OPENXR)
  if (!p.BeginXR(quit, error)) return false;
  // Publish once before SDL polling and input sampling, even on non-rendering frames
  // so loss of focus/tracking releases every control without advancing emulation.
  return p.input->Sync(!quit && Focused(), error);
#else
  return false;
#endif
}
bool Presenter::Draw(SDL_Texture* flat_scene, SDL_Texture* overlay, unsigned fw, unsigned fh, bool flat_only,
                     std::string& error) {
  auto& p = *impl_;
  auto* renderer = p.renderer;
  if (!p.begun)
    return true;
  SDL_Texture* previous = SDL_GetRenderTarget(renderer);
  int ww = 0, wh = 0;
  SDL_GetRenderOutputSize(renderer, &ww, &wh);
  if (p.render) {
    if (menu::Shown()) {
      if (!p.ui || ww != p.ui_w || wh != p.ui_h) {
        if (p.ui)
          SDL_DestroyTexture(p.ui);
        p.ui = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, ww, wh);
        if (!p.ui) {
          error = SDL_GetError();
          return false;
        }
        SDL_SetTextureBlendMode(p.ui, SDL_BLENDMODE_BLEND);
        p.ui_w = ww;
        p.ui_h = wh;
      }
      SDL_SetRenderTarget(renderer, p.ui);
      SDL_SetRenderDrawColor(renderer, 0, 0, 0, 0);
      SDL_RenderClear(renderer);
      menu::Draw(renderer, ww, wh);
    }
    for (auto& eye : p.eyes) {
      auto& view = eye.view;
      view.width = float(eye.width);
      view.height = float(eye.height);
      view.metres_per_unit = p.options.metres_per_unit;
      view.distance = p.options.distance;
      if (!SDL_SetRenderTarget(renderer, eye.target)) {
        error = SDL_GetError();
        return false;
      }
      SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
      SDL_RenderClear(renderer);
      if (flat_only)
        stereo::DrawPanel(renderer, flat_scene, view);
      else
        remaster::DrawStereo(renderer, view, overlay, fw, fh);
      if (menu::Shown())
        stereo::DrawPanel(renderer, p.ui, view);
#if defined(TEMPEST_OPENXR)
      if (!p.options.preview) {
        if (!SDL_FlushRenderer(renderer)) {
          error = SDL_GetError();
          return false;
        }
        uint32_t index = 0;
        XrSwapchainImageAcquireInfo acquire{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
        if (!p.Check(xrAcquireSwapchainImage(eye.swapchain, &acquire, &index), "acquire eye image", error))
          return false;
        XrSwapchainImageWaitInfo wait{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
        wait.timeout = XR_INFINITE_DURATION;
        if (!p.Check(xrWaitSwapchainImage(eye.swapchain, &wait), "wait eye image", error))
          return false;
        auto* source = static_cast<ID3D11Texture2D*>(SDL_GetPointerProperty(
            SDL_GetTextureProperties(eye.target), SDL_PROP_TEXTURE_D3D11_TEXTURE_POINTER, nullptr));
        if (!source) {
          error = "Cannot access the eye's D3D11 texture.";
          return false;
        }
        p.context->CopyResource(eye.images[index].texture, source);
        // Submit copies before releasing the runtime-owned image; no CPU readback.
        p.context->Flush();
        XrSwapchainImageReleaseInfo release{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
        if (!p.Check(xrReleaseSwapchainImage(eye.swapchain, &release), "release eye image", error))
          return false;
      }
#endif
    }
    SDL_SetRenderTarget(renderer, previous);
    // Mirror both eye images; headset presentation is paced by xrWaitFrame, not this window.
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    const float size = std::min(float(ww) / 2, float(wh));
    for (size_t i = 0; i < p.eyes.size(); ++i) {
      SDL_FRect dst{float(ww) / 2 * i + (float(ww) / 2 - size) / 2, (wh - size) / 2, size, size};
      SDL_RenderTexture(renderer, p.eyes[i].target, nullptr, &dst);
    }
  } else
    SDL_SetRenderTarget(renderer, previous);
#if defined(TEMPEST_OPENXR)
  if (!p.options.preview)
    return p.EndXR(error);
#endif
  p.begun = false;
  return true;
}
}  // namespace t2kvr
