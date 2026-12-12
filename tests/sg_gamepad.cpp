#define NOMINMAX
#define DIRECTINPUT_VERSION 0x0800
#include <windows.h>
#include <dinput.h>
#include "sg/gamepad_input.h"
#include "sg/gamepad_state.h"
#include <cstdio>
#include <cstdlib>

namespace {
sgstereo::GamepadState input;
bool active = true, physical = false;
GUID enumerated;
unsigned count = 0;
void Require(bool value, const char* message) {
  if (!value) { std::fprintf(stderr, "SG gamepad: %s\n", message); std::exit(1); }
}
BOOL CALLBACK Capture(const DIDEVICEINSTANCEA* device, void*) {
  enumerated = device->guidInstance;
  ++count;
  return DIENUM_CONTINUE;
}
HRESULT STDMETHODCALLTYPE Enumerate(void*, DWORD, LPDIENUMDEVICESCALLBACKA callback, void* user, DWORD) {
  if (physical) {
    DIDEVICEINSTANCEA native{};
    native.dwSize = sizeof(native);
    native.guidInstance.Data1 = 123;
    callback(&native, user);
  }
  return DI_OK;
}
HRESULT STDMETHODCALLTYPE Create(void*, REFGUID, void**, void*) { return E_FAIL; }
}  // namespace
namespace sgstereo {
bool ReadGamepad(GamepadState& state) { state = active ? input : GamepadState{}; return active; }
}  // namespace sgstereo
int main() {
  // Exercise the actual in-process device through the same COM interface as the game.
  static void* table[5] = {nullptr, nullptr, nullptr, reinterpret_cast<void*>(&Create), reinterpret_cast<void*>(&Enumerate)};
  struct { void** table; } fake{table};
  sgstereo::InstallVirtualGamepad(&fake, IID_IDirectInput8A, nullptr);
  auto* di = reinterpret_cast<IDirectInput8A*>(&fake);
  Require(SUCCEEDED(di->EnumDevices(DI8DEVCLASS_GAMECTRL, Capture, nullptr, DIEDFL_ATTACHEDONLY)) && count == 1,
          "no hardware must expose one virtual pad");
  IDirectInputDevice8A* pad = nullptr;
  Require(SUCCEEDED(di->CreateDevice(enumerated, &pad, nullptr)) && pad, "virtual pad must be creatable");
  DIDEVCAPS caps{sizeof(caps)};
  Require(SUCCEEDED(pad->GetCapabilities(&caps)) && caps.dwAxes == 5 && caps.dwButtons == 10,
          "pad must advertise the game's native controls");
  Require(SUCCEEDED(pad->SetDataFormat(&c_dfDIJoystick2)), "standard 272-byte game format must be accepted");
  DIPROPRANGE range{{sizeof(range), sizeof(DIPROPHEADER), 0, DIPH_DEVICE}, -1000, 1000};
  Require(SUCCEEDED(pad->SetProperty(DIPROP_RANGE, &range.diph)), "game's signed axis range must be honored");
  Require(SUCCEEDED(pad->Acquire()), "virtual pad must acquire without desktop focus");
  input.left_x = 1; input.left_y = -1; input.right_x = -0.5f; input.right_y = 0.5f;
  input.right_trigger = 1; input.buttons[0] = input.buttons[7] = true;
  DIJOYSTATE2 state;
  Require(SUCCEEDED(pad->GetDeviceState(sizeof(state), &state)), "state must be readable");
  Require(state.lX == 1000 && state.lY == -1000 && state.lZ == -1000 && state.lRx == -500 && state.lRy == 500,
          "sticks and combined trigger axis must reach the correct native offsets");
  Require(state.rgbButtons[0] == 0x80 && state.rgbButtons[7] == 0x80 && state.rgbButtons[1] == 0 &&
          state.rgdwPOV[0] == 0xffffffff && state.lVX == 0 && state.lFX == 0,
          "button ordering, neutral POV and absent optional axes must be correct");
  active = false;
  pad->GetDeviceState(sizeof(state), &state);
  Require(state.lX == 0 && state.lZ == 0 && !state.rgbButtons[0], "focus loss must release all XR controls");
  active = true;
  input = {}; input.left_x = 1; input.buttons[1] = true;
  state = {}; state.lRx = -750; state.rgbButtons[0] = 0x80;
  Require(sgstereo::MergeGamepad(sizeof(state), &state, true) && state.lX == 1000 && state.lRx == -750 &&
          state.rgbButtons[0] && state.rgbButtons[1], "XR must merge without dropping physical controls");
  Require(sgstereo::MergeGamepad(sizeof(state), &state, false) && state.lRx == 0 && !state.rgbButtons[0] &&
          state.rgbButtons[1] && state.rgdwPOV[0] == 0xffffffff, "failed native reads must start from neutral");
  count = 0; physical = true;
  di->EnumDevices(DI8DEVCLASS_GAMECTRL, Capture, nullptr, DIEDFL_ATTACHEDONLY);
  Require(count == 1 && enumerated.Data1 == 123, "physical enumeration must not gain a competing virtual pad");
  Require(sgstereo::StickAxis(0.1f) == 0 && sgstereo::StickAxis(1) == 1 && sgstereo::StickAxis(-1) == -1,
          "XR stick deadzone must preserve full travel");
  pad->Release();
  std::puts("SG virtual DirectInput gamepad, native merging and focus-loss release passed");
}
