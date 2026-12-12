#pragma once
#include <openxr/openxr.h>
#include "t2k_vr_gamepad.h"
#include <cstdio>
#include <cstring>
#include <vector>

namespace t2kvr {
class XRInput {
 public:
  ~XRInput() { if (set_) xrDestroyActionSet(set_); }
  SDL_Gamepad* Pad() const { return controller_.Pad(); }
  bool Init(XrInstance instance, XrSession session, std::string& error) {
    instance_ = instance;
    session_ = session;
    XrActionSetCreateInfo set{XR_TYPE_ACTION_SET_CREATE_INFO};
    std::strcpy(set.actionSetName, "gamepad");
    std::strcpy(set.localizedActionSetName, "Tempest 2000 controls");
    if (!Check(xrCreateActionSet(instance_, &set, &set_), "create action set", error)) return false;
    auto create = [&](const char* name, const char* label, XrActionType type, XrAction& action) {
      XrActionCreateInfo make{XR_TYPE_ACTION_CREATE_INFO};
      std::strcpy(make.actionName, name);
      std::strcpy(make.localizedActionName, label);
      make.actionType = type;
      return Check(xrCreateAction(set_, &make, &action), "create input action", error);
    };
    for (unsigned i = 0; i < 2; ++i)
      if (!create(i ? "right_stick" : "left_stick", i ? "Right stick" : "Left stick",
                  XR_ACTION_TYPE_VECTOR2F_INPUT, sticks_[i]) ||
          !create(i ? "right_trigger" : "left_trigger", i ? "RT / Jump" : "LT / Jump",
                  XR_ACTION_TYPE_FLOAT_INPUT, triggers_[i])) return false;
    const unsigned indices[] = {SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_WEST,
        SDL_GAMEPAD_BUTTON_NORTH, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
        SDL_GAMEPAD_BUTTON_BACK, SDL_GAMEPAD_BUTTON_START};
    const char* names[] = {"a", "b", "x", "y", "left_bumper", "right_bumper", "back", "start"};
    const char* labels[] = {"A / Fire / Confirm", "B / Superzapper / Cancel", "X / Jump", "Y / Option",
        "LB / Camera", "RB / Superzapper", "Back / Settings", "Start / Pause"};
    for (unsigned i = 0; i < std::size(indices); ++i)
      if (!create(names[i], labels[i], XR_ACTION_TYPE_BOOLEAN_INPUT, buttons_[indices[i]])) return false;
    if (!Path("/user/hand/left", hands_[0], error) || !Path("/user/hand/right", hands_[1], error)) return false;
    const char* profiles[] = {"/interaction_profiles/oculus/touch_controller",
        "/interaction_profiles/valve/index_controller", "/interaction_profiles/htc/vive_controller",
        "/interaction_profiles/microsoft/motion_controller", "/interaction_profiles/khr/simple_controller"};
    for (unsigned profile = 0; profile < std::size(profiles); ++profile) {
      std::vector<XrActionSuggestedBinding> bindings;
      auto bind = [&](XrAction action, unsigned hand, const char* component) {
        XrPath path;
        if (!Path(std::string(hand ? "/user/hand/right/input/" : "/user/hand/left/input/") + component, path, error)) return false;
        bindings.push_back({action, path});
        return true;
      };
      for (unsigned hand = 0; hand < 2; ++hand) {
        if (profile == 4) {
          if (!bind(buttons_[hand ? SDL_GAMEPAD_BUTTON_SOUTH : SDL_GAMEPAD_BUTTON_WEST], hand, "select/click") ||
              !bind(buttons_[hand ? SDL_GAMEPAD_BUTTON_START : SDL_GAMEPAD_BUTTON_BACK], hand, "menu/click")) return false;
          continue;
        }
        if (!bind(sticks_[hand], hand, profile == 2 ? "trackpad" : "thumbstick") ||
            !bind(triggers_[hand], hand, "trigger/value")) return false;
        if (profile < 2) {
          if (!bind(buttons_[hand ? SDL_GAMEPAD_BUTTON_SOUTH : SDL_GAMEPAD_BUTTON_WEST], hand,
                    profile == 0 && !hand ? "x/click" : "a/click") ||
              !bind(buttons_[hand ? SDL_GAMEPAD_BUTTON_EAST : SDL_GAMEPAD_BUTTON_NORTH], hand,
                    profile == 0 && !hand ? "y/click" : "b/click") ||
              !bind(buttons_[hand ? SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER : SDL_GAMEPAD_BUTTON_LEFT_SHOULDER], hand, "squeeze/value") ||
              !bind(buttons_[hand ? SDL_GAMEPAD_BUTTON_START : SDL_GAMEPAD_BUTTON_BACK], hand, "thumbstick/click")) return false;
          if (profile == 0 && !hand && !bind(buttons_[SDL_GAMEPAD_BUTTON_START], hand, "menu/click")) return false;
        } else {
          // Wand/WMR layouts keep all five game functions reachable without turning a
          // trigger pull into both Fire and Jump. Menus use the same A/B controls.
          if (!bind(buttons_[hand ? SDL_GAMEPAD_BUTTON_SOUTH : SDL_GAMEPAD_BUTTON_WEST], hand,
                    profile == 2 ? "trackpad/click" : "thumbstick/click") ||
              !bind(buttons_[hand ? SDL_GAMEPAD_BUTTON_START : SDL_GAMEPAD_BUTTON_BACK], hand, "menu/click")) return false;
          if (profile == 2) {
            if (!bind(buttons_[hand ? SDL_GAMEPAD_BUTTON_EAST : SDL_GAMEPAD_BUTTON_NORTH], hand, "squeeze/click")) return false;
          } else if (!bind(buttons_[hand ? SDL_GAMEPAD_BUTTON_EAST : SDL_GAMEPAD_BUTTON_NORTH], hand, "trackpad/click") ||
                     !bind(buttons_[hand ? SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER : SDL_GAMEPAD_BUTTON_LEFT_SHOULDER], hand, "squeeze/click")) return false;
        }
      }
      XrInteractionProfileSuggestedBinding suggestion{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
      if (!Path(profiles[profile], suggestion.interactionProfile, error)) return false;
      suggestion.countSuggestedBindings = uint32_t(bindings.size());
      suggestion.suggestedBindings = bindings.data();
      const auto result = xrSuggestInteractionProfileBindings(instance_, &suggestion);
      if (result == XR_ERROR_PATH_UNSUPPORTED)
        std::fprintf(stderr, "[T2K-VR-INPUT] profile unavailable: %s\n", profiles[profile]);
      else if (!Check(result, "suggest controller bindings", error)) return false;
    }
    XrSessionActionSetsAttachInfo attach{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
    attach.countActionSets = 1;
    attach.actionSets = &set_;
    if (!Check(xrAttachSessionActionSets(session_, &attach), "attach controller actions", error)) return false;
    if (!controller_.Init(error)) return false;
    std::fprintf(stderr, "[T2K-VR-INPUT] OpenXR actions attached; SDL gamepad ready\n");
    return true;
  }
  bool Sync(bool focused, std::string& error) {
    ControllerState output;
    bool available = false;
    if (focused) {
      XrActiveActionSet active{set_, XR_NULL_PATH};
      XrActionsSyncInfo sync{XR_TYPE_ACTIONS_SYNC_INFO};
      sync.countActiveActionSets = 1;
      sync.activeActionSets = &active;
      const auto result = xrSyncActions(session_, &sync);
      if (!Check(result, "sync actions", error)) return false;
      if (result == XR_SUCCESS) {
        auto get = [](XrAction action) {
          XrActionStateGetInfo info{XR_TYPE_ACTION_STATE_GET_INFO};
          info.action = action;
          return info;
        };
        for (unsigned i = 0; i < 2; ++i) {
          auto info = get(sticks_[i]);
          XrActionStateVector2f stick{XR_TYPE_ACTION_STATE_VECTOR2F};
          if (!Check(xrGetActionStateVector2f(session_, &info, &stick), "read stick", error)) return false;
          if (stick.isActive) {
            available = true;
            output.axes[i ? SDL_GAMEPAD_AXIS_RIGHTX : SDL_GAMEPAD_AXIS_LEFTX] = StickAxis(stick.currentState.x);
            output.axes[i ? SDL_GAMEPAD_AXIS_RIGHTY : SDL_GAMEPAD_AXIS_LEFTY] = -StickAxis(stick.currentState.y);
          }
          info = get(triggers_[i]);
          XrActionStateFloat trigger{XR_TYPE_ACTION_STATE_FLOAT};
          if (!Check(xrGetActionStateFloat(session_, &info, &trigger), "read trigger", error)) return false;
          if (trigger.isActive) {
            available = true;
            output.axes[i ? SDL_GAMEPAD_AXIS_RIGHT_TRIGGER : SDL_GAMEPAD_AXIS_LEFT_TRIGGER] = trigger.currentState;
          }
          XrInteractionProfileState profile{XR_TYPE_INTERACTION_PROFILE_STATE};
          if (!Check(xrGetCurrentInteractionProfile(session_, hands_[i], &profile), "read controller profile", error)) return false;
          if (profile.interactionProfile != profiles_[i]) {
            profiles_[i] = profile.interactionProfile;
            char name[XR_MAX_PATH_LENGTH]{};
            uint32_t length = 0;
            if (profile.interactionProfile && !Check(xrPathToString(instance_, profile.interactionProfile,
                sizeof(name), &length, name), "read profile name", error)) return false;
            std::fprintf(stderr, "[T2K-VR-INPUT] %s profile: %s\n", i ? "right" : "left", name[0] ? name : "none");
          }
        }
        for (unsigned i = 0; i < buttons_.size(); ++i) {
          if (!buttons_[i]) continue;
          auto info = get(buttons_[i]);
          XrActionStateBoolean button{XR_TYPE_ACTION_STATE_BOOLEAN};
          if (!Check(xrGetActionStateBoolean(session_, &info, &button), "read button", error)) return false;
          if (button.isActive) { available = true; output.buttons[i] = button.currentState != XR_FALSE; }
        }
      }
    }
    if (available != active_) std::fprintf(stderr, "[T2K-VR-INPUT] controllers %s\n", available ? "active" : "inactive");
    active_ = available;
    return controller_.Publish(output, error);
  }
 private:
  bool Check(XrResult result, const char* operation, std::string& error) const {
    if (XR_SUCCEEDED(result)) return true;
    char text[XR_MAX_RESULT_STRING_SIZE]{};
    xrResultToString(instance_, result, text);
    error = std::string(operation) + ": " + text;
    std::fprintf(stderr, "[T2K-VR-INPUT] %s\n", error.c_str());
    return false;
  }
  bool Path(const std::string& text, XrPath& path, std::string& error) const {
    return Check(xrStringToPath(instance_, text.c_str(), &path), "create controller path", error);
  }
  XrInstance instance_ = XR_NULL_HANDLE;
  XrSession session_ = XR_NULL_HANDLE;
  XrActionSet set_ = XR_NULL_HANDLE;
  std::array<XrAction, 2> sticks_{}, triggers_{};
  std::array<XrAction, SDL_GAMEPAD_BUTTON_COUNT> buttons_{};
  std::array<XrPath, 2> hands_{}, profiles_{};
  bool active_ = false;
  Controller controller_;
};
}  // namespace t2kvr
