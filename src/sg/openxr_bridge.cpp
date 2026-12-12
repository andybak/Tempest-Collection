// The game remains D3D9. This first 32-bit OpenXR bridge transports completed eye images through CPU memory.
// That keeps the game's original resource/pool semantics; it is a correctness prototype, not a low-latency
// path.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "openxr_bridge.h"
#include <array>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>
#if defined(SG_OPENXR)
#include <d3d11.h>
#include <dxgi1_2.h>
#include <wrl/client.h>
#define XR_USE_PLATFORM_WIN32
#define XR_USE_GRAPHICS_API_D3D11
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
using Microsoft::WRL::ComPtr;
#endif

namespace sgstereo {
namespace {
// Use the manifest's supported opt-out only in this process while creating an instance.
class LayerEnvironment {
 public:
  explicit LayerEnvironment(const std::vector<std::string>& variables, void (*log)(const char*, ...)) {
    for (const auto& name : variables) {
      SetLastError(ERROR_SUCCESS);
      const DWORD needed = GetEnvironmentVariableA(name.c_str(), nullptr, 0);
      Saved old{name, {}, needed != 0 || GetLastError() != ERROR_ENVVAR_NOT_FOUND};
      if (needed) {
        std::vector<char> value(needed);
        GetEnvironmentVariableA(name.c_str(), value.data(), needed);
        old.value = value.data();
      }
      if (SetEnvironmentVariableA(name.c_str(), "1")) {
        saved_.push_back(std::move(old));
        if (log) log("[SG-VR] incompatible API-layer opt-out: %s\n", name.c_str());
      }
    }
  }
  ~LayerEnvironment() {
    for (auto it = saved_.rbegin(); it != saved_.rend(); ++it)
      SetEnvironmentVariableA(it->name.c_str(), it->existed ? it->value.c_str() : nullptr);
  }

 private:
  struct Saved {
    std::string name, value;
    bool existed;
  };
  std::vector<Saved> saved_;
};
}  // namespace
struct OpenXRBridge::Impl {
  unsigned width = 0, height = 0;
  std::string runtime_name;
  void (*logger)(const char*, ...) = nullptr;
  std::array<stereo::View, 2> eyes;
#if defined(SG_OPENXR)
  XrInstance instance = XR_NULL_HANDLE;
  XrSystemId system = XR_NULL_SYSTEM_ID;
  XrSession session = XR_NULL_HANDLE;
  XrSpace space = XR_NULL_HANDLE, head_space = XR_NULL_HANDLE;
  XrSessionState state = XR_SESSION_STATE_UNKNOWN;
  XrActionSet action_set = XR_NULL_HANDLE;
  std::array<XrAction, 2> sticks{}, triggers{};
  std::array<XrAction, 10> buttons{};
  std::array<XrPath, 2> hands{}, profiles{};
  bool input_error_logged = false, input_active = false;
  XrFrameState frame{XR_TYPE_FRAME_STATE};
  std::array<XrView, 2> views{{{XR_TYPE_VIEW}, {XR_TYPE_VIEW}}};
  std::array<XrSwapchain, 2> chains{};
  std::array<std::vector<XrSwapchainImageD3D11KHR>, 2> images;
  std::array<bool, 2> uploaded{};
  ComPtr<ID3D11Device> device;
  ComPtr<ID3D11DeviceContext> context;
  bool running = false, begun = false, render = false, recenter = true, rgba = false;
  stereo::Pose anchor;
  std::vector<uint32_t> converted;
  bool Check(XrResult r, const char* operation, std::string& error) {
    if (XR_SUCCEEDED(r)) return true;
    char result[XR_MAX_RESULT_STRING_SIZE]{};
    if (instance) xrResultToString(instance, r, result);
    if (!result[0] && r == XR_ERROR_FILE_ACCESS_ERROR) std::strcpy(result, "XR_ERROR_FILE_ACCESS_ERROR");
    if (!result[0] && r == XR_ERROR_RUNTIME_UNAVAILABLE) std::strcpy(result, "XR_ERROR_RUNTIME_UNAVAILABLE");
    error = std::string(operation) + ": " + (result[0] ? result : std::to_string(r));
    return false;
  }
  static stereo::Pose Pose(const XrPosef& p) {
    return {{p.orientation.x, p.orientation.y, p.orientation.z, p.orientation.w},
            {p.position.x, p.position.y, p.position.z}};
  }
  ~Impl() {
    if (begun) {
      render = false;
      std::string error;
      Finish(error);
    }
    if (head_space) xrDestroySpace(head_space);
    if (space) xrDestroySpace(space);
    for (auto chain : chains)
      if (chain) xrDestroySwapchain(chain);
    if (session) xrDestroySession(session);
    if (action_set) xrDestroyActionSet(action_set);
    if (instance) xrDestroyInstance(instance);
  }
  bool Actions(std::string& error) {
    XrActionSetCreateInfo set{XR_TYPE_ACTION_SET_CREATE_INFO};
    std::strcpy(set.actionSetName, "gamepad");
    std::strcpy(set.localizedActionSetName, "Space Giraffe gamepad");
    if (!Check(xrCreateActionSet(instance, &set, &action_set), "create gamepad action set", error)) return false;
    auto create = [&](const char* name, const char* label, XrActionType type, XrAction& action) {
      XrActionCreateInfo make{XR_TYPE_ACTION_CREATE_INFO};
      std::strcpy(make.actionName, name);
      std::strcpy(make.localizedActionName, label);
      make.actionType = type;
      return Check(xrCreateAction(action_set, &make, &action), "create gamepad action", error);
    };
    for (unsigned i = 0; i < 2; ++i) {
      if (!create(i ? "right_stick" : "left_stick", i ? "Right stick" : "Left stick",
                  XR_ACTION_TYPE_VECTOR2F_INPUT, sticks[i]) ||
          !create(i ? "right_trigger" : "left_trigger", i ? "Right trigger" : "Left trigger",
                  XR_ACTION_TYPE_FLOAT_INPUT, triggers[i])) return false;
    }
    const char* names[] = {"a", "b", "x", "y", "left_bumper", "right_bumper", "back", "start", "left_click", "right_click"};
    const char* labels[] = {"A / Confirm", "B / Cancel", "X", "Y", "Left bumper", "Right bumper", "Back", "Start / Pause", "Left stick click", "Right stick click"};
    for (unsigned i = 0; i < buttons.size(); ++i)
      if (!create(names[i], labels[i], XR_ACTION_TYPE_BOOLEAN_INPUT, buttons[i])) return false;
    auto path = [&](const std::string& text, XrPath& out) {
      return Check(xrStringToPath(instance, text.c_str(), &out), "create input path", error);
    };
    if (!path("/user/hand/left", hands[0]) || !path("/user/hand/right", hands[1])) return false;
    // All profiles here are core OpenXR 1.0. A runtime can remap these named actions.
    for (int profile = 0; profile < 5; ++profile) {
      const char* profile_names[] = {"/interaction_profiles/oculus/touch_controller",
          "/interaction_profiles/valve/index_controller", "/interaction_profiles/htc/vive_controller",
          "/interaction_profiles/microsoft/motion_controller", "/interaction_profiles/khr/simple_controller"};
      std::vector<XrActionSuggestedBinding> bindings;
      auto bind = [&](XrAction action, unsigned hand, const char* component) {
        XrPath p;
        if (!path(std::string(hand ? "/user/hand/right/input/" : "/user/hand/left/input/") + component, p)) return false;
        bindings.push_back({action, p});
        return true;
      };
      for (unsigned hand = 0; hand < 2; ++hand) {
        if (profile == 4) {
          if (!bind(buttons[hand ? 0 : 2], hand, "select/click") ||
              !bind(buttons[hand ? 7 : 6], hand, "menu/click")) return false;
          continue;
        }
        if (!bind(sticks[hand], hand, profile == 2 ? "trackpad" : "thumbstick") ||
            !bind(triggers[hand], hand, profile < 2 && hand ? "a/click" : "trigger/value") ||
            !bind(buttons[4 + hand], hand, profile < 2 ? "squeeze/value" : "squeeze/click")) return false;
        // Stick clicks are reachable Back/Start controls even on Index (no app menu button).
        if (!bind(buttons[6 + hand], hand, profile == 2 ? "trackpad/click" : "thumbstick/click")) return false;
        if (profile < 2) {
          // Touch/Index: right trigger fires (native A); right A drives native RT (Superzapper).
          if (!bind(buttons[hand ? 0 : 2], hand, hand ? "trigger/value" : profile == 0 ? "x/click" : "a/click") ||
              !bind(buttons[hand ? 1 : 3], hand, profile == 0 && !hand ? "y/click" : "b/click")) return false;
        } else {
          // Wand/WMR controllers have no ABXY: trigger clicks confirm/cancel in menus.
          if (!bind(buttons[hand ? 0 : 1], hand, "trigger/value")) return false;
        }
        if ((profile == 0 && hand == 0) || profile == 2 || profile == 3)
          if (!bind(buttons[7], hand, "menu/click")) return false;
      }
      XrInteractionProfileSuggestedBinding suggestion{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
      if (!path(profile_names[profile], suggestion.interactionProfile)) return false;
      suggestion.countSuggestedBindings = uint32_t(bindings.size());
      suggestion.suggestedBindings = bindings.data();
      const auto r = xrSuggestInteractionProfileBindings(instance, &suggestion);
      if (r != XR_ERROR_PATH_UNSUPPORTED && !Check(r, "suggest controller bindings", error)) return false;
    }
    XrSessionActionSetsAttachInfo attach{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
    attach.countActionSets = 1;
    attach.actionSets = &action_set;
    return Check(xrAttachSessionActionSets(session, &attach), "attach gamepad actions", error);
  }
  bool Finish(std::string& error) {
    if (!begun) return true;
    std::array<XrCompositionLayerProjectionView, 2> pv;
    for (unsigned i = 0; i < 2; ++i) {
      pv[i] = {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW};
      pv[i].pose = views[i].pose;
      pv[i].fov = views[i].fov;
      pv[i].subImage.swapchain = chains[i];
      pv[i].subImage.imageRect.extent = {int32_t(width), int32_t(height)};
    }
    XrCompositionLayerProjection layer{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
    layer.space = space;
    layer.viewCount = 2;
    layer.views = pv.data();
    const XrCompositionLayerBaseHeader* layers[] = {
        reinterpret_cast<const XrCompositionLayerBaseHeader*>(&layer)};
    XrFrameEndInfo end{XR_TYPE_FRAME_END_INFO};
    end.displayTime = frame.predictedDisplayTime;
    end.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    end.layerCount = render && uploaded[0] && uploaded[1] ? 1 : 0;
    end.layers = end.layerCount ? layers : nullptr;
    begun = false;
    return Check(xrEndFrame(session, &end), "end OpenXR frame", error);
  }
#endif
};
OpenXRBridge::OpenXRBridge() : p_(std::make_unique<Impl>()) {}
OpenXRBridge::~OpenXRBridge() = default;
bool OpenXRBridge::Init(unsigned width, unsigned height, void (*logger)(const char*, ...),
                        const std::vector<std::string>& disabled_layers, std::string& error) {
#if !defined(SG_OPENXR)
  error = "This helper was built without OpenXR. Build with tools\\build_sg_helper.bat --openxr <SDK-root>.";
  return false;
#else
  auto& p = *p_;
  p.logger = logger;
  LayerEnvironment layer_environment(disabled_layers, logger);
  const char* extension = XR_KHR_D3D11_ENABLE_EXTENSION_NAME;
  XrInstanceCreateInfo create{XR_TYPE_INSTANCE_CREATE_INFO};
  create.enabledExtensionCount = 1;
  create.enabledExtensionNames = &extension;
  std::strcpy(create.applicationInfo.applicationName, "Space Giraffe VR");
  std::strcpy(create.applicationInfo.engineName, "Tempest Collection");
  create.applicationInfo.apiVersion = XR_MAKE_VERSION(1, 0, 0);
  if (!p.Check(xrCreateInstance(&create, &p.instance), "create OpenXR instance", error)) return false;
  XrInstanceProperties properties{XR_TYPE_INSTANCE_PROPERTIES};
  if (XR_SUCCEEDED(xrGetInstanceProperties(p.instance, &properties))) p.runtime_name = properties.runtimeName;
  XrSystemGetInfo get{XR_TYPE_SYSTEM_GET_INFO};
  get.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
  if (!p.Check(xrGetSystem(p.instance, &get, &p.system), "find OpenXR headset", error)) return false;
  PFN_xrGetD3D11GraphicsRequirementsKHR get_requirements = nullptr;
  if (!p.Check(xrGetInstanceProcAddr(p.instance, "xrGetD3D11GraphicsRequirementsKHR",
                                     reinterpret_cast<PFN_xrVoidFunction*>(&get_requirements)),
               "get D3D11 extension", error))
    return false;
  XrGraphicsRequirementsD3D11KHR requirements{XR_TYPE_GRAPHICS_REQUIREMENTS_D3D11_KHR};
  if (!p.Check(get_requirements(p.instance, p.system, &requirements), "query OpenXR GPU", error))
    return false;
  ComPtr<IDXGIFactory1> factory;
  ComPtr<IDXGIAdapter1> adapter;
  if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) {
    error = "Cannot enumerate D3D11 adapters.";
    return false;
  }
  for (UINT index = 0;; ++index) {
    ComPtr<IDXGIAdapter1> candidate;
    if (factory->EnumAdapters1(index, &candidate) == DXGI_ERROR_NOT_FOUND) break;
    if (!candidate) break;
    DXGI_ADAPTER_DESC1 desc{};
    candidate->GetDesc1(&desc);
    if (std::memcmp(&desc.AdapterLuid, &requirements.adapterLuid, sizeof(LUID)) == 0) {
      adapter = candidate;
      break;
    }
  }
  if (!adapter) {
    error = "The OpenXR graphics adapter was not found.";
    return false;
  }
  const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1,
                                      D3D_FEATURE_LEVEL_10_0};
  D3D_FEATURE_LEVEL level;
  if (FAILED(D3D11CreateDevice(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr,
                               D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels, UINT(std::size(levels)),
                               D3D11_SDK_VERSION, &p.device, &level, &p.context)) ||
      level < requirements.minFeatureLevel) {
    error = "Cannot create a D3D11 device meeting the OpenXR requirements.";
    return false;
  }
  XrGraphicsBindingD3D11KHR graphics{XR_TYPE_GRAPHICS_BINDING_D3D11_KHR};
  graphics.device = p.device.Get();
  XrSessionCreateInfo make_session{XR_TYPE_SESSION_CREATE_INFO};
  make_session.next = &graphics;
  make_session.systemId = p.system;
  if (!p.Check(xrCreateSession(p.instance, &make_session, &p.session), "create OpenXR session", error))
    return false;
  if (!p.Actions(error)) return false;
  XrReferenceSpaceCreateInfo reference{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
  reference.poseInReferenceSpace.orientation.w = 1;
  reference.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
  if (!p.Check(xrCreateReferenceSpace(p.session, &reference, &p.space), "create OpenXR local space", error))
    return false;
  reference.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW;
  if (!p.Check(xrCreateReferenceSpace(p.session, &reference, &p.head_space), "create OpenXR head space",
               error))
    return false;
  uint32_t count = 0;
  if (!p.Check(xrEnumerateViewConfigurationViews(
                   p.instance, p.system, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 0, &count, nullptr),
               "count stereo views", error))
    return false;
  if (count != 2) {
    error = "The runtime must expose two primary stereo views.";
    return false;
  }
  std::array<XrViewConfigurationView, 2> configs{
      {{XR_TYPE_VIEW_CONFIGURATION_VIEW}, {XR_TYPE_VIEW_CONFIGURATION_VIEW}}};
  if (!p.Check(
          xrEnumerateViewConfigurationViews(p.instance, p.system, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO,
                                            2, &count, configs.data()),
          "read stereo views", error))
    return false;
  p.width = std::min({width, configs[0].maxImageRectWidth, configs[1].maxImageRectWidth,
      std::max(configs[0].recommendedImageRectWidth, configs[1].recommendedImageRectWidth)});
  p.height = std::min({height, configs[0].maxImageRectHeight, configs[1].maxImageRectHeight,
      std::max(configs[0].recommendedImageRectHeight, configs[1].recommendedImageRectHeight)});
  if (p.logger) p.logger("[SG-VR] OpenXR recommended eye resolution: %ux%u\n", p.width, p.height);
  if (!p.Check(xrEnumerateSwapchainFormats(p.session, 0, &count, nullptr), "count eye formats", error))
    return false;
  std::vector<int64_t> formats(count);
  if (!p.Check(xrEnumerateSwapchainFormats(p.session, count, &count, formats.data()), "read eye formats",
               error))
    return false;
  int64_t format = 0;
  for (auto f : {DXGI_FORMAT_B8G8R8A8_UNORM_SRGB, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB})
    if (std::find(formats.begin(), formats.end(), f) != formats.end()) {
      format = f;
      break;
    }
  if (!format) {
    error = "The runtime needs BGRA8/RGBA8 sRGB eye images.";
    return false;
  }
  p.rgba = format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
  for (unsigned i = 0; i < 2; ++i) {
    XrSwapchainCreateInfo info{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    info.usageFlags = XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT | XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
    info.format = format;
    info.sampleCount = 1;
    info.width = p.width;
    info.height = p.height;
    info.faceCount = info.arraySize = info.mipCount = 1;
    if (!p.Check(xrCreateSwapchain(p.session, &info, &p.chains[i]), "create OpenXR eye", error)) return false;
    if (!p.Check(xrEnumerateSwapchainImages(p.chains[i], 0, &count, nullptr), "count eye images", error))
      return false;
    p.images[i].resize(count, {XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR});
    if (!p.Check(
            xrEnumerateSwapchainImages(p.chains[i], count, &count,
                                       reinterpret_cast<XrSwapchainImageBaseHeader*>(p.images[i].data())),
            "read eye images", error))
      return false;
  }
  return true;
#endif
}
bool OpenXRBridge::Begin(bool& render, bool& quit, std::string& error) {
  render = quit = false;
#if !defined(SG_OPENXR)
  error = "OpenXR support is not compiled in.";
  return false;
#else
  auto& p = *p_;
  p.uploaded = {false, false};
  XrEventDataBuffer event{XR_TYPE_EVENT_DATA_BUFFER};
  XrResult result;
  while ((result = xrPollEvent(p.instance, &event)) == XR_SUCCESS) {
    if (event.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
      p.state = reinterpret_cast<XrEventDataSessionStateChanged*>(&event)->state;
      if (p.logger) p.logger("[SG-VR] OpenXR session state %d\n", int(p.state));
      if (p.state == XR_SESSION_STATE_READY) {
        XrSessionBeginInfo begin{XR_TYPE_SESSION_BEGIN_INFO};
        begin.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
        if (!p.Check(xrBeginSession(p.session, &begin), "begin OpenXR session", error)) return false;
        p.running = true;
      } else if (p.state == XR_SESSION_STATE_STOPPING) {
        if (!p.Check(xrEndSession(p.session), "stop OpenXR session", error)) return false;
        p.running = false;
      } else if (p.state == XR_SESSION_STATE_EXITING || p.state == XR_SESSION_STATE_LOSS_PENDING)
        quit = true;
    } else if (event.type == XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING)
      quit = true;
    else if (event.type == XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING)
      p.recenter = true;
    event = {XR_TYPE_EVENT_DATA_BUFFER};
  }
  if (result != XR_EVENT_UNAVAILABLE && !p.Check(result, "poll OpenXR events", error)) return false;
  p.render = false;
  if (!p.running || quit) return true;
  XrFrameWaitInfo wait{XR_TYPE_FRAME_WAIT_INFO};
  p.frame = {XR_TYPE_FRAME_STATE};
  if (!p.Check(xrWaitFrame(p.session, &wait, &p.frame), "wait OpenXR frame", error)) return false;
  XrFrameBeginInfo begin{XR_TYPE_FRAME_BEGIN_INFO};
  if (!p.Check(xrBeginFrame(p.session, &begin), "begin OpenXR frame", error)) return false;
  p.begun = true;
  XrViewLocateInfo locate{XR_TYPE_VIEW_LOCATE_INFO};
  locate.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
  locate.displayTime = p.frame.predictedDisplayTime;
  locate.space = p.space;
  XrViewState state{XR_TYPE_VIEW_STATE};
  uint32_t count = 0;
  if (!p.Check(xrLocateViews(p.session, &locate, &state, 2, &count, p.views.data()), "locate OpenXR eyes",
               error))
    return false;
  const auto valid = XR_VIEW_STATE_ORIENTATION_VALID_BIT | XR_VIEW_STATE_POSITION_VALID_BIT;
  if (!p.frame.shouldRender || count != 2 || (state.viewStateFlags & valid) != valid) return true;
  if (p.recenter) {
    XrSpaceLocation location{XR_TYPE_SPACE_LOCATION};
    if (!p.Check(xrLocateSpace(p.head_space, p.space, p.frame.predictedDisplayTime, &location),
                 "recenter OpenXR", error))
      return false;
    const auto flags = XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
    if ((location.locationFlags & flags) != flags) return true;
    p.anchor = Impl::Pose(location.pose);
    const auto q = p.anchor.orientation;
    float yaw = std::atan2(2 * (q.w * q.y + q.x * q.z), 1 - 2 * (q.y * q.y + q.x * q.x));
    p.anchor.orientation = {0, std::sin(yaw / 2), 0, std::cos(yaw / 2)};
    p.recenter = false;
  }
  for (unsigned i = 0; i < 2; ++i) {
    auto& view = p.eyes[i];
    view.eye = stereo::Relative(p.anchor, Impl::Pose(p.views[i].pose));
    view.left = std::tan(p.views[i].fov.angleLeft);
    view.right = std::tan(p.views[i].fov.angleRight);
    view.up = std::tan(p.views[i].fov.angleUp);
    view.down = std::tan(p.views[i].fov.angleDown);
  }
  p.render = render = true;
  return true;
#endif
}
const stereo::View& OpenXRBridge::Eye(unsigned eye) const { return p_->eyes.at(eye); }
unsigned OpenXRBridge::Width() const { return p_->width; }
unsigned OpenXRBridge::Height() const { return p_->height; }
const std::string& OpenXRBridge::RuntimeName() const { return p_->runtime_name; }
void OpenXRBridge::Recenter() {
#if defined(SG_OPENXR)
  p_->recenter = true;
#endif
}
bool OpenXRBridge::Upload(unsigned eye, const void* bgra, unsigned pitch, std::string& error) {
#if !defined(SG_OPENXR)
  return false;
#else
  auto& p = *p_;
  if (!p.begun || !p.render || eye >= 2) return false;
  uint32_t index = 0;
  XrSwapchainImageAcquireInfo acquire{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
  if (!p.Check(xrAcquireSwapchainImage(p.chains[eye], &acquire, &index), "acquire eye image", error))
    return false;
  XrSwapchainImageWaitInfo wait{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
  wait.timeout = XR_INFINITE_DURATION;
  if (!p.Check(xrWaitSwapchainImage(p.chains[eye], &wait), "wait eye image", error)) return false;
  const void* pixels = bgra;
  if (p.rgba) {
    p.converted.resize(size_t(p.width) * p.height);
    for (unsigned y = 0; y < p.height; ++y)
      for (unsigned x = 0; x < p.width; ++x) {
        uint32_t v;
        std::memcpy(&v, static_cast<const uint8_t*>(bgra) + size_t(y) * pitch + x * 4, 4);
        p.converted[size_t(y) * p.width + x] = (v & 0xff00ff00u) | ((v & 255) << 16) | ((v >> 16) & 255);
      }
    pixels = p.converted.data();
    pitch = p.width * 4;
  }
  p.context->UpdateSubresource(p.images[eye][index].texture, 0, nullptr, pixels, pitch, 0);
  p.context->Flush();
  XrSwapchainImageReleaseInfo release{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
  if (!p.Check(xrReleaseSwapchainImage(p.chains[eye], &release), "release eye image", error)) return false;
  p.uploaded[eye] = true;
  return true;
#endif
}
bool OpenXRBridge::End(std::string& error) {
#if defined(SG_OPENXR)
  return p_->Finish(error);
#else
  return true;
#endif
}
bool OpenXRBridge::ReadGamepad(GamepadState& output) {
  output = {};
#if !defined(SG_OPENXR)
  return false;
#else
  auto& p = *p_;
  if (!p.running || p.state != XR_SESSION_STATE_FOCUSED) return false;
  XrActiveActionSet active{p.action_set, XR_NULL_PATH};
  XrActionsSyncInfo sync{XR_TYPE_ACTIONS_SYNC_INFO};
  sync.countActiveActionSets = 1;
  sync.activeActionSets = &active;
  auto result = xrSyncActions(p.session, &sync);
  if (result != XR_SUCCESS) {
    if (XR_FAILED(result) && !p.input_error_logged && p.logger) {
      std::string error;
      p.Check(result, "sync controller actions", error);
      p.logger("[SG-VR-INPUT] %s\n", error.c_str());
      p.input_error_logged = true;
    }
    return false;
  }
  bool available = false;
  auto get = [&](XrAction action) {
    XrActionStateGetInfo info{XR_TYPE_ACTION_STATE_GET_INFO};
    info.action = action;
    return info;
  };
  for (unsigned i = 0; i < 2; ++i) {
    auto info = get(p.sticks[i]);
    XrActionStateVector2f stick{XR_TYPE_ACTION_STATE_VECTOR2F};
    if (XR_SUCCEEDED(xrGetActionStateVector2f(p.session, &info, &stick)) && stick.isActive) {
      available = true;
      (i ? output.right_x : output.left_x) = StickAxis(stick.currentState.x);
      // DirectInput increases Y downwards.
      (i ? output.right_y : output.left_y) = -StickAxis(stick.currentState.y);
    }
    info = get(p.triggers[i]);
    XrActionStateFloat trigger{XR_TYPE_ACTION_STATE_FLOAT};
    if (XR_SUCCEEDED(xrGetActionStateFloat(p.session, &info, &trigger)) && trigger.isActive) {
      available = true;
      (i ? output.right_trigger : output.left_trigger) = std::clamp(trigger.currentState, 0.0f, 1.0f);
    }
    XrInteractionProfileState profile{XR_TYPE_INTERACTION_PROFILE_STATE};
    if (XR_SUCCEEDED(xrGetCurrentInteractionProfile(p.session, p.hands[i], &profile)) &&
        profile.interactionProfile != p.profiles[i]) {
      p.profiles[i] = profile.interactionProfile;
      char name[XR_MAX_PATH_LENGTH]{};
      uint32_t length = 0;
      if (profile.interactionProfile) xrPathToString(p.instance, profile.interactionProfile, sizeof(name), &length, name);
      if (p.logger) p.logger("[SG-VR-INPUT] %s profile: %s\n", i ? "right" : "left", name[0] ? name : "none");
    }
  }
  for (unsigned i = 0; i < p.buttons.size(); ++i) {
    auto info = get(p.buttons[i]);
    XrActionStateBoolean button{XR_TYPE_ACTION_STATE_BOOLEAN};
    if (XR_SUCCEEDED(xrGetActionStateBoolean(p.session, &info, &button)) && button.isActive) {
      available = true;
      output.buttons[i] = button.currentState != XR_FALSE;
    }
  }
  if (available != p.input_active && p.logger)
    p.logger("[SG-VR-INPUT] controller gamepad %s\n", available ? "active" : "inactive");
  p.input_active = available;
  return available;
#endif
}
}  // namespace sgstereo
