#include "t2k_vr_gamepad.h"
#include "controls.h"
#include "settings.h"
#include "t2k_menu.h"
#include <cstdio>
#include <cstdlib>

static void Require(bool value, const char* message) {
  if (!value) {
    std::fprintf(stderr, "T2K VR input: %s (%s)\n", message, SDL_GetError());
    std::exit(1);
  }
}
int main() {
  Require(SDL_Init(SDL_INIT_GAMEPAD), "SDL input initialization");
  {
    t2kvr::Controller xr;
    std::string error;
    Require(xr.Init(error), "XR virtual gamepad initialization");
    auto* pad = xr.Pad();
    const int defaults[controls::kButtonCount] = {t2k_menu::kFire, t2k_menu::kZap, t2k_menu::kJump,
        t2k_menu::kOption, t2k_menu::kCamera, t2k_menu::kZap, t2k_menu::kJump, t2k_menu::kJump,
        t2k_menu::kPause, t2k_menu::kNone, t2k_menu::kNone};
    controls::Setup({{"fire", "Fire"}, {"jump", "Jump"}, {"zap", "Superzapper"}, {"option", "Option"},
                     {"pause", "Pause"}, {"camera", "Camera"}}, defaults);
    Require(controls::Held(pad) == 0 && SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) == 0 &&
            SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) == 0, "fresh pad and triggers must be neutral");
    t2kvr::ControllerState state;
    state.axes[SDL_GAMEPAD_AXIS_LEFTX] = t2kvr::StickAxis(1);
    state.axes[SDL_GAMEPAD_AXIS_LEFTY] = -t2kvr::StickAxis(1);
    state.buttons[SDL_GAMEPAD_BUTTON_SOUTH] = true;
    Require(xr.Publish(state, error), "publish stick and Fire");
    Require(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX) == 32767 &&
            SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY) == -32767,
            "XR movement must reach gameplay and menu axes with SDL's Y convention");
    Require(controls::FnHeld(controls::Held(pad), t2k_menu::kFire), "A must use the existing Fire binding");
    state = {};
    state.axes[SDL_GAMEPAD_AXIS_RIGHT_TRIGGER] = 1;
    Require(xr.Publish(state, error), "publish trigger");
    Require(controls::FnHeld(controls::Held(pad), t2k_menu::kJump) &&
            !controls::FnHeld(controls::Held(pad), t2k_menu::kFire), "RT must jump without also firing");
    state = {};
    state.buttons[SDL_GAMEPAD_BUTTON_EAST] = true;
    state.buttons[SDL_GAMEPAD_BUTTON_START] = true;
    state.buttons[SDL_GAMEPAD_BUTTON_BACK] = true;
    Require(xr.Publish(state, error), "publish Zap, Pause and Settings");
    Require(controls::FnHeld(controls::Held(pad), t2k_menu::kZap) &&
            controls::FnHeld(controls::Held(pad), t2k_menu::kPause) &&
            SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_BACK), "native button ordering must reach all actions");
    settings::Set("bind_b", "camera");
    Require(controls::FnHeld(controls::Held(pad), t2k_menu::kCamera) &&
            !controls::FnHeld(controls::Held(pad), t2k_menu::kZap), "existing remapping must apply to XR controls");
    Require(xr.Publish({}, error) && controls::Held(pad) == 0 &&
            !SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_BACK) &&
            SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) == 0 &&
            SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX) == 0, "focus loss must release all controls");
    SDL_Event event{};
    event.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    event.gbutton.which = SDL_GetGamepadID(pad);
    Require(t2kvr::Controller::OwnsEvent(pad, event), "XR events must be kept out of physical-pad selection");
    ++event.gbutton.which;
    Require(!t2kvr::Controller::OwnsEvent(pad, event), "physical-pad events must still reach pad selection");
    Require(t2kvr::StickAxis(0.1f) == 0 && t2kvr::StickAxis(1) == 1 && t2kvr::StickAxis(-1) == -1,
            "stick deadzone must retain full movement range");
  }
  SDL_Quit();
  std::puts("T2K VR SDL input, game bindings, remapping, selection and focus-loss release passed");
}
