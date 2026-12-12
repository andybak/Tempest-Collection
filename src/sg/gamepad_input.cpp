#define NOMINMAX
#define DIRECTINPUT_VERSION 0x0800
#include <windows.h>
#include <dinput.h>
#include "gamepad_input.h"
#include "stereo_renderer.h"
#include <array>
#include <cstring>
#include <vector>
#include <type_traits>

namespace sgstereo {
namespace {
const GUID pad_guid = {0x94c8d46b, 0x2f77, 0x47b4, {0xb6, 0xd1, 0x6d, 0x9b, 0xca, 0x17, 0x18, 0x51}};
void (*log_input)(const char*, ...) = nullptr;
void Neutral(DIJOYSTATE2& state) {
  state = {};
  for (auto& pov : state.rgdwPOV) pov = 0xffffffff;
}
std::array<LONG, 5> Axes(const GamepadState& state) {
  return {LONG(std::lround(state.left_x * 1000)), LONG(std::lround(state.left_y * 1000)),
          LONG(std::lround((state.left_trigger - state.right_trigger) * 1000)),
          LONG(std::lround(state.right_x * 1000)), LONG(std::lround(state.right_y * 1000))};
}
template<class T> void Name(T* target, const char* name) {
  do { *target++ = T(*name); } while (*name++);
}
struct Ansi {
  using Device = IDirectInputDevice8A;
  using Instance = DIDEVICEINSTANCEA;
  using Object = DIDEVICEOBJECTINSTANCEA;
  using EnumObjects = LPDIENUMDEVICEOBJECTSCALLBACKA;
  using EnumDevices = LPDIENUMDEVICESCALLBACKA;
  using EnumEffects = LPDIENUMEFFECTSCALLBACKA;
  using EffectInfo = DIEFFECTINFOA;
  using ActionFormat = DIACTIONFORMATA;
  using ImageInfo = DIDEVICEIMAGEINFOHEADERA;
  using Text = LPCSTR;
  static bool IID(REFIID id) { return id == IID_IDirectInputDevice8A || id == IID_IDirectInputDevice7A ||
      id == IID_IDirectInputDevice2A || id == IID_IDirectInputDeviceA; }
};
struct Wide {
  using Device = IDirectInputDevice8W;
  using Instance = DIDEVICEINSTANCEW;
  using Object = DIDEVICEOBJECTINSTANCEW;
  using EnumObjects = LPDIENUMDEVICEOBJECTSCALLBACKW;
  using EnumDevices = LPDIENUMDEVICESCALLBACKW;
  using EnumEffects = LPDIENUMEFFECTSCALLBACKW;
  using EffectInfo = DIEFFECTINFOW;
  using ActionFormat = DIACTIONFORMATW;
  using ImageInfo = DIDEVICEIMAGEINFOHEADERW;
  using Text = LPCWSTR;
  static bool IID(REFIID id) { return id == IID_IDirectInputDevice8W || id == IID_IDirectInputDevice7W ||
      id == IID_IDirectInputDevice2W || id == IID_IDirectInputDeviceW; }
};
template<class T> typename T::Instance Instance() {
  typename T::Instance instance{};
  instance.dwSize = sizeof(instance);
  instance.guidInstance = instance.guidProduct = pad_guid;
  instance.dwDevType = DI8DEVTYPE_GAMEPAD | (DI8DEVTYPEGAMEPAD_STANDARD << 8);
  instance.wUsagePage = 1;
  instance.wUsage = 5;
  Name(instance.tszInstanceName, "Space Giraffe OpenXR gamepad");
  Name(instance.tszProductName, "Space Giraffe OpenXR gamepad");
  return instance;
}
template<class T> class Pad final : public T::Device {
  LONG refs_ = 1;
  bool acquired_ = false;
  DWORD size_ = 0, deadzone_ = 0;
  std::vector<DIOBJECTDATAFORMAT> format_;
  std::array<DIPROPRANGE, 5> ranges_{};
  std::vector<typename T::Object> objects_;
  int Axis(DWORD object, DWORD how) const {
    if (how == DIPH_BYID && DIDFT_GETTYPE(object) == DIDFT_ABSAXIS) {
      const auto index = DIDFT_GETINSTANCE(object);
      return index < 5 ? int(index) : -1;
    }
    if (how == DIPH_BYOFFSET)
      for (const auto& entry : format_)
        if (entry.dwOfs == object && (entry.dwType & DIDFT_AXIS))
          return int(DIDFT_GETINSTANCE(entry.dwType));
    return -1;
  }
 public:
  Pad() {
    const GUID* guids[] = {&GUID_XAxis, &GUID_YAxis, &GUID_ZAxis, &GUID_RxAxis, &GUID_RyAxis};
    const char* labels[] = {"Left X", "Left Y", "Triggers", "Right X", "Right Y"};
    for (unsigned i = 0; i < 16; ++i) {
      typename T::Object object{};
      object.dwSize = sizeof(object);
      if (i < 5) {
        object.guidType = *guids[i];
        object.dwOfs = i * 4;
        object.dwType = DIDFT_ABSAXIS | DIDFT_MAKEINSTANCE(i);
        object.dwFlags = DIDOI_ASPECTPOSITION;
        Name(object.tszName, labels[i]);
        ranges_[i].lMin = 0;
        ranges_[i].lMax = 65535;
      } else if (i == 5) {
        object.guidType = GUID_POV;
        object.dwOfs = DIJOFS_POV(0);
        object.dwType = DIDFT_POV | DIDFT_MAKEINSTANCE(0);
        Name(object.tszName, "D-pad");
      } else {
        object.guidType = GUID_Button;
        object.dwOfs = DIJOFS_BUTTON(i - 6);
        object.dwType = DIDFT_PSHBUTTON | DIDFT_MAKEINSTANCE(i - 6);
        Name(object.tszName, "Gamepad button");
      }
      objects_.push_back(object);
    }
  }
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) noexcept override {
    if (!out) return E_POINTER;
    *out = nullptr;
    if (iid != IID_IUnknown && !T::IID(iid)) return E_NOINTERFACE;
    *out = static_cast<typename T::Device*>(this);
    AddRef();
    return S_OK;
  }
  ULONG STDMETHODCALLTYPE AddRef() noexcept override { return InterlockedIncrement(&refs_); }
  ULONG STDMETHODCALLTYPE Release() noexcept override {
    const auto refs = InterlockedDecrement(&refs_);
    if (!refs) delete this;
    return refs;
  }
  HRESULT STDMETHODCALLTYPE GetCapabilities(LPDIDEVCAPS caps) noexcept override {
    if (!caps || caps->dwSize != sizeof(*caps)) return DIERR_INVALIDPARAM;
    *caps = {};
    caps->dwSize = sizeof(*caps);
    caps->dwFlags = DIDC_ATTACHED | DIDC_EMULATED;
    caps->dwDevType = Instance<T>().dwDevType;
    caps->dwAxes = 5; caps->dwButtons = 10; caps->dwPOVs = 1;
    return DI_OK;
  }
  HRESULT STDMETHODCALLTYPE EnumObjects(typename T::EnumObjects callback, void* user, DWORD flags) noexcept override {
    if (!callback) return DIERR_INVALIDPARAM;
    for (const auto& object : objects_)
      if ((!flags || (object.dwType & flags)) && callback(&object, user) == DIENUM_STOP) break;
    return DI_OK;
  }
  HRESULT STDMETHODCALLTYPE GetProperty(REFGUID prop, LPDIPROPHEADER header) noexcept override {
    if (!header) return DIERR_INVALIDPARAM;
    const auto id = reinterpret_cast<uintptr_t>(&prop);
    if (id == 4 && header->dwSize == sizeof(DIPROPRANGE)) {
      const auto axis = Axis(header->dwObj, header->dwHow);
      if (axis < 0 || axis >= 5) return DIERR_OBJECTNOTFOUND;
      auto* range = reinterpret_cast<DIPROPRANGE*>(header);
      range->lMin = ranges_[axis].lMin; range->lMax = ranges_[axis].lMax;
    } else if (header->dwSize == sizeof(DIPROPDWORD) && (id == 1 || id == 2 || id == 5 || id == 6)) {
      reinterpret_cast<DIPROPDWORD*>(header)->dwData = id == 5 ? deadzone_ : id == 6 ? 10000 : 0;
    } else return DIERR_UNSUPPORTED;
    return DI_OK;
  }
  HRESULT STDMETHODCALLTYPE SetProperty(REFGUID prop, LPCDIPROPHEADER header) noexcept override {
    if (!header) return DIERR_INVALIDPARAM;
    const auto id = reinterpret_cast<uintptr_t>(&prop);
    if (id == 4 && header->dwSize == sizeof(DIPROPRANGE)) {
      const auto* range = reinterpret_cast<const DIPROPRANGE*>(header);
      if (range->lMin >= range->lMax) return DIERR_INVALIDPARAM;
      const auto axis = Axis(header->dwObj, header->dwHow);
      if (header->dwHow != DIPH_DEVICE && (axis < 0 || axis >= 5)) return DIERR_OBJECTNOTFOUND;
      for (int i = 0; i < 5; ++i) if (header->dwHow == DIPH_DEVICE || axis == i) ranges_[i] = *range;
    } else if (id == 5 && header->dwSize == sizeof(DIPROPDWORD)) {
      deadzone_ = std::min(DWORD(10000), reinterpret_cast<const DIPROPDWORD*>(header)->dwData);
    } else if (id != 1 && id != 2 && id != 6) return DIERR_UNSUPPORTED;
    return DI_OK;
  }
  HRESULT STDMETHODCALLTYPE Acquire() noexcept override { acquired_ = true; return DI_OK; }
  HRESULT STDMETHODCALLTYPE Unacquire() noexcept override { acquired_ = false; return DI_OK; }
  HRESULT STDMETHODCALLTYPE GetDeviceState(DWORD size, void* data) noexcept override {
    if (!acquired_) return DIERR_NOTACQUIRED;
    if (!data || size != size_) return DIERR_INVALIDPARAM;
    std::memset(data, 0, size);
    GamepadState state;
    ReadGamepad(state);  // Neutral while the runtime owns focus or controllers are disconnected.
    const auto axes = Axes(state);
    for (const auto& entry : format_) {
      const auto type = DIDFT_GETTYPE(entry.dwType);
      const auto index = DIDFT_GETINSTANCE(entry.dwType);
      if (type & DIDFT_AXIS) {
        LONG value = 0;
        if (index < 5) {
          float axis = axes[index] / 1000.0f;
          const float dz = deadzone_ / 10000.0f;
          if (std::fabs(axis) < dz) axis = 0;
          value = LONG(std::lround(ranges_[index].lMin + (axis + 1) * 0.5 *
                                  (double(ranges_[index].lMax) - ranges_[index].lMin)));
        }
        std::memcpy(static_cast<BYTE*>(data) + entry.dwOfs, &value, 4);
      } else if (type & DIDFT_POV) {
        const DWORD pov = 0xffffffff;
        std::memcpy(static_cast<BYTE*>(data) + entry.dwOfs, &pov, 4);
      } else if ((type & DIDFT_BUTTON) && index < state.buttons.size())
        static_cast<BYTE*>(data)[entry.dwOfs] = state.buttons[index] ? 0x80 : 0;
    }
    return DI_OK;
  }
  HRESULT STDMETHODCALLTYPE GetDeviceData(DWORD, LPDIDEVICEOBJECTDATA, LPDWORD count, DWORD) noexcept override {
    if (count) *count = 0;
    return DIERR_NOTBUFFERED;
  }
  HRESULT STDMETHODCALLTYPE SetDataFormat(LPCDIDATAFORMAT format) noexcept override {
    if (!format || format->dwSize != sizeof(*format) || format->dwObjSize != sizeof(DIOBJECTDATAFORMAT) ||
        !format->rgodf || format->dwDataSize > 65536 || format->dwNumObjs > 1024) return DIERR_INVALIDPARAM;
    for (DWORD i = 0; i < format->dwNumObjs; ++i) {
      const auto& object = format->rgodf[i];
      const DWORD bytes = object.dwType & DIDFT_BUTTON ? 1 : 4;
      if (object.dwOfs > format->dwDataSize || bytes > format->dwDataSize - object.dwOfs) return DIERR_INVALIDPARAM;
    }
    size_ = format->dwDataSize;
    format_.clear();
    const GUID* axis_guids[] = {&GUID_XAxis, &GUID_YAxis, &GUID_ZAxis, &GUID_RxAxis, &GUID_RyAxis};
    for (DWORD i = 0; i < format->dwNumObjs; ++i) {
      auto object = format->rgodf[i];
      const DWORD type = DIDFT_GETTYPE(object.dwType);
      unsigned instance = DIDFT_GETINSTANCE(object.dwType);
      if (type & DIDFT_AXIS) {
        // c_dfDIJoystick2 asks for ANYINSTANCE by GUID, including optional velocity/
        // acceleration/force fields. Resolve position axes only; leave absent fields zero.
        if ((object.dwFlags & DIDOI_ASPECTMASK) && (object.dwFlags & DIDOI_ASPECTMASK) != DIDOI_ASPECTPOSITION) continue;
        if (object.pguid) {
          instance = 5;
          for (unsigned axis = 0; axis < 5; ++axis)
            if (*object.pguid == *axis_guids[axis]) instance = axis;
        }
        if (instance >= 5) continue;
      } else if (type & DIDFT_BUTTON) {
        if (instance == DIDFT_GETINSTANCE(DIDFT_ANYINSTANCE)) {
          if (object.dwOfs < DIJOFS_BUTTON(0)) continue;
          instance = object.dwOfs - DIJOFS_BUTTON(0);
        }
        if (instance >= 10) continue;
      } else if (type & DIDFT_POV) {
        instance = 0;
      } else continue;
      object.dwType = type | DIDFT_MAKEINSTANCE(instance);
      format_.push_back(object);
    }
    if (log_input) log_input("[SG-VR-INPUT] virtual pad format: %lu bytes, %lu objects\n", size_, format->dwNumObjs);
    return DI_OK;
  }
  HRESULT STDMETHODCALLTYPE SetEventNotification(HANDLE event) noexcept override { return event ? DIERR_UNSUPPORTED : DI_OK; }
  HRESULT STDMETHODCALLTYPE SetCooperativeLevel(HWND, DWORD) noexcept override { return DI_OK; }
  HRESULT STDMETHODCALLTYPE GetObjectInfo(typename T::Object* out, DWORD object, DWORD how) noexcept override {
    if (!out || out->dwSize != sizeof(*out)) return DIERR_INVALIDPARAM;
    for (const auto& entry : objects_)
      if ((how == DIPH_BYID && entry.dwType == object) || (how == DIPH_BYOFFSET && entry.dwOfs == object)) {
        *out = entry; return DI_OK;
      }
    return DIERR_OBJECTNOTFOUND;
  }
  HRESULT STDMETHODCALLTYPE GetDeviceInfo(typename T::Instance* out) noexcept override {
    if (!out || out->dwSize != sizeof(*out)) return DIERR_INVALIDPARAM;
    *out = Instance<T>(); return DI_OK;
  }
  HRESULT STDMETHODCALLTYPE RunControlPanel(HWND, DWORD) noexcept override { return DIERR_UNSUPPORTED; }
  HRESULT STDMETHODCALLTYPE Initialize(HINSTANCE, DWORD, REFGUID) noexcept override { return DI_OK; }
  HRESULT STDMETHODCALLTYPE CreateEffect(REFGUID, LPCDIEFFECT, LPDIRECTINPUTEFFECT* out, LPUNKNOWN) noexcept override {
    if (out) *out = nullptr; return DIERR_UNSUPPORTED;
  }
  HRESULT STDMETHODCALLTYPE EnumEffects(typename T::EnumEffects, void*, DWORD) noexcept override { return DI_OK; }
  HRESULT STDMETHODCALLTYPE GetEffectInfo(typename T::EffectInfo*, REFGUID) noexcept override { return DIERR_UNSUPPORTED; }
  HRESULT STDMETHODCALLTYPE GetForceFeedbackState(LPDWORD out) noexcept override { if (out) *out = 0; return DIERR_UNSUPPORTED; }
  HRESULT STDMETHODCALLTYPE SendForceFeedbackCommand(DWORD) noexcept override { return DIERR_UNSUPPORTED; }
  HRESULT STDMETHODCALLTYPE EnumCreatedEffectObjects(LPDIENUMCREATEDEFFECTOBJECTSCALLBACK, void*, DWORD) noexcept override { return DI_OK; }
  HRESULT STDMETHODCALLTYPE Escape(LPDIEFFESCAPE) noexcept override { return DIERR_UNSUPPORTED; }
  HRESULT STDMETHODCALLTYPE Poll() noexcept override { return acquired_ ? DI_OK : DIERR_NOTACQUIRED; }
  HRESULT STDMETHODCALLTYPE SendDeviceData(DWORD, LPCDIDEVICEOBJECTDATA, LPDWORD, DWORD) noexcept override { return DIERR_UNSUPPORTED; }
  HRESULT STDMETHODCALLTYPE EnumEffectsInFile(typename T::Text, LPDIENUMEFFECTSINFILECALLBACK, void*, DWORD) noexcept override { return DI_OK; }
  HRESULT STDMETHODCALLTYPE WriteEffectToFile(typename T::Text, DWORD, LPDIFILEEFFECT, DWORD) noexcept override { return DIERR_UNSUPPORTED; }
  HRESULT STDMETHODCALLTYPE BuildActionMap(typename T::ActionFormat*, typename T::Text, DWORD) noexcept override { return DIERR_UNSUPPORTED; }
  HRESULT STDMETHODCALLTYPE SetActionMap(typename T::ActionFormat*, typename T::Text, DWORD) noexcept override { return DIERR_UNSUPPORTED; }
  HRESULT STDMETHODCALLTYPE GetImageInfo(typename T::ImageInfo*) noexcept override { return DIERR_UNSUPPORTED; }
};

template<class T> struct Hooks {
  using Create = HRESULT(STDMETHODCALLTYPE*)(void*, REFGUID, void**, void*);
  using Enum = HRESULT(STDMETHODCALLTYPE*)(void*, DWORD, typename T::EnumDevices, void*, DWORD);
  inline static Create create = nullptr;
  inline static Enum enumerate = nullptr;
  struct Context { typename T::EnumDevices callback; void* user; bool found = false; };
  static BOOL CALLBACK Visit(const typename T::Instance* device, void* raw) {
    auto& context = *static_cast<Context*>(raw);
    context.found = true;
    return context.callback(device, context.user);
  }
  static HRESULT STDMETHODCALLTYPE EnumDevices(void* input, DWORD type, typename T::EnumDevices callback,
                                               void* user, DWORD flags) {
    if (!callback) return DIERR_INVALIDPARAM;
    Context context{callback, user};
    const auto result = enumerate(input, type, Visit, &context, flags);
    if (SUCCEEDED(result) && !context.found && !(flags & DIEDFL_FORCEFEEDBACK) &&
        (type == DI8DEVCLASS_GAMECTRL || type == DI8DEVCLASS_ALL || type == DI8DEVTYPE_GAMEPAD)) {
      const auto instance = Instance<T>();
      callback(&instance, user);
      if (log_input) log_input("[SG-VR-INPUT] exposed virtual gamepad (no physical pad enumerated)\n");
    }
    return result;
  }
  static HRESULT STDMETHODCALLTYPE CreateDevice(void* input, REFGUID guid, void** out, void* outer) {
    if (guid != pad_guid) return create(input, guid, out, outer);
    if (!out) return E_POINTER;
    *out = nullptr;
    if (outer) return CLASS_E_NOAGGREGATION;
    *out = static_cast<typename T::Device*>(new Pad<T>());
    if (log_input) log_input("[SG-VR-INPUT] created virtual gamepad\n");
    return DI_OK;
  }
  static void Install(void* input) {
    auto** table = *static_cast<void***>(input);
    auto patch = [&](unsigned index, void* hook, auto& original) {
      if (table[index] == hook) return;
      DWORD protect;
      if (!VirtualProtect(&table[index], sizeof(void*), PAGE_READWRITE, &protect)) return;
      original = reinterpret_cast<std::remove_reference_t<decltype(original)>>(table[index]);
      table[index] = hook;
      VirtualProtect(&table[index], sizeof(void*), protect, &protect);
    };
    patch(3, reinterpret_cast<void*>(&CreateDevice), create);
    patch(4, reinterpret_cast<void*>(&EnumDevices), enumerate);
  }
};
}  // namespace
bool MergeGamepad(DWORD size, void* data, bool valid) {
  if (!data || (size != sizeof(DIJOYSTATE) && size != sizeof(DIJOYSTATE2))) return false;
  GamepadState state;
  if (!ReadGamepad(state)) return false;
  if (!valid) {
    DIJOYSTATE2 neutral;
    Neutral(neutral);
    std::memcpy(data, &neutral, size);
  }
  // SG requests the standard DIJOYSTATE2 format and sets all five axes to [-1000,1000].
  const auto axes = Axes(state);
  for (unsigned i = 0; i < axes.size(); ++i) {
    LONG value;
    std::memcpy(&value, static_cast<BYTE*>(data) + i * 4, 4);
    if (std::abs(axes[i]) > std::abs(value)) std::memcpy(static_cast<BYTE*>(data) + i * 4, &axes[i], 4);
  }
  for (unsigned i = 0; i < state.buttons.size(); ++i)
    if (state.buttons[i]) static_cast<BYTE*>(data)[DIJOFS_BUTTON(i)] |= 0x80;
  return true;
}
void InstallVirtualGamepad(void* input, REFIID iid, void (*logger)(const char*, ...)) {
  log_input = logger;
  if (iid == IID_IDirectInput8A) Hooks<Ansi>::Install(input);
  else if (iid == IID_IDirectInput8W) Hooks<Wide>::Install(input);
}
}  // namespace sgstereo
