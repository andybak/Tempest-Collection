#pragma once
#include <algorithm>
#include <cmath>

namespace sgstereo {
struct Placement {
  float distance = 1.0f, height = 0;
  // Axes use the existing SDL/DirectInput convention: stick up is negative Y.
  void Move(float right_x, float right_y, float seconds) {
    if (!std::isfinite(seconds) || seconds <= 0) return;
    const float step = std::min(seconds, 0.05f) * 0.8f;  // metres per second
    if (std::isfinite(right_y)) distance = std::clamp(distance + right_y * step, 0.1f, 20.0f);
    if (std::isfinite(right_x)) height = std::clamp(height + right_x * step, -5.0f, 5.0f);
  }
};
}  // namespace sgstereo
