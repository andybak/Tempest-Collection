#pragma once
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <string>

namespace t2kvr {
struct ControllerState {
  // Sticks: [-1,1], with SDL Y positive down. Triggers: [0,1].
  std::array<float, SDL_GAMEPAD_AXIS_COUNT> axes{};
  std::array<bool, SDL_GAMEPAD_BUTTON_COUNT> buttons{};
};
inline float StickAxis(float value) {
  if (!std::isfinite(value)) return 0;
  constexpr float deadzone = 0.18f;
  return std::copysign(std::max(0.0f, (std::min(1.0f, std::fabs(value)) - deadzone) / (1 - deadzone)), value);
}
// A private SDL pad lets the existing controls, remapping and menus read XR input.
// It is merged explicitly with pads::Current(), including when a physical pad is selected by name.
class Controller {
 public:
  Controller() = default;
  Controller(const Controller&) = delete;
  Controller& operator=(const Controller&) = delete;
  ~Controller() {
    if (pad_) SDL_CloseGamepad(pad_);
    if (id_) SDL_DetachVirtualJoystick(id_);
    if (background_changed_) {
      if (had_background_) SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, background_.c_str());
      else SDL_ResetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS);
    }
  }
  bool Init(std::string& error) {
    const char* old = SDL_GetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS);
    had_background_ = old != nullptr;
    if (old) background_ = old;
    background_changed_ = true;
    // Headset focus and desktop-window focus are independent. OpenXR gates publication below.
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.name = "Tempest 2000 OpenXR controllers";
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    desc.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1;
    desc.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1;
    id_ = SDL_AttachVirtualJoystick(&desc);
    if (id_) pad_ = SDL_OpenGamepad(id_);
    if (!pad_) { error = SDL_GetError(); return false; }
    return Publish({}, error);
  }
  SDL_Gamepad* Pad() const { return pad_; }
  static bool OwnsEvent(SDL_Gamepad* pad, const SDL_Event& event) {
    if (!pad) return false;
    const auto id = SDL_GetGamepadID(pad);
    switch (event.type) {
      case SDL_EVENT_GAMEPAD_ADDED:
      case SDL_EVENT_GAMEPAD_REMOVED:
      case SDL_EVENT_GAMEPAD_REMAPPED: return event.gdevice.which == id;
      case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
      case SDL_EVENT_GAMEPAD_BUTTON_UP: return event.gbutton.which == id;
      case SDL_EVENT_GAMEPAD_AXIS_MOTION: return event.gaxis.which == id;
      default: return false;
    }
  }
  bool Publish(const ControllerState& input, std::string& error) {
    if (!pad_) { error = "OpenXR gamepad is not initialized."; return false; }
    auto* joystick = SDL_GetGamepadJoystick(pad_);
    for (int axis = 0; axis < SDL_GAMEPAD_AXIS_COUNT; ++axis) {
      float value = std::isfinite(input.axes[axis]) ? input.axes[axis] : 0;
      const bool trigger = axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
      const float raw = trigger ? std::clamp(value, 0.0f, 1.0f) * 65535 - 32768
                                : std::clamp(value, -1.0f, 1.0f) * 32767;
      if (!SDL_SetJoystickVirtualAxis(joystick, axis, Sint16(std::lround(raw)))) {
        error = SDL_GetError(); return false;
      }
    }
    for (int button = 0; button < SDL_GAMEPAD_BUTTON_COUNT; ++button)
      if (!SDL_SetJoystickVirtualButton(joystick, button, input.buttons[button])) {
        error = SDL_GetError(); return false;
      }
    SDL_UpdateJoysticks();
    return true;
  }
 private:
  SDL_JoystickID id_ = 0;
  SDL_Gamepad* pad_ = nullptr;
  bool background_changed_ = false, had_background_ = false;
  std::string background_;
};
}  // namespace t2kvr
