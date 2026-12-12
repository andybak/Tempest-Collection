#pragma once
#include <array>
#include <algorithm>
#include <cmath>

namespace sgstereo {
struct GamepadState {
  float left_x = 0, left_y = 0, right_x = 0, right_y = 0;
  float left_trigger = 0, right_trigger = 0;
  // Native DirectInput Xbox ordering: A, B, X, Y, LB, RB, Back, Start, L3, R3.
  std::array<bool, 10> buttons{};
};
inline float StickAxis(float value) {
  if (!std::isfinite(value)) return 0;
  constexpr float deadzone = 0.18f;
  return std::copysign(std::max(0.0f, (std::min(1.0f, std::fabs(value)) - deadzone) / (1 - deadzone)), value);
}
}  // namespace sgstereo
