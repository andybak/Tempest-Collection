// Small, graphics-API-independent camera used by the T2K VR prototype.
#pragma once
#include <algorithm>
#include <cmath>

namespace stereo {
struct Vec3 {
  float x = 0, y = 0, z = 0;
};
struct Quat {
  float x = 0, y = 0, z = 0, w = 1;
};
struct Pose {
  Quat orientation;
  Vec3 position;
};

inline Vec3 Rotate(Quat q, Vec3 v) {
  const Vec3 t{2 * (q.y * v.z - q.z * v.y), 2 * (q.z * v.x - q.x * v.z), 2 * (q.x * v.y - q.y * v.x)};
  return {v.x + q.w * t.x + q.y * t.z - q.z * t.y, v.y + q.w * t.y + q.z * t.x - q.x * t.z,
          v.z + q.w * t.z + q.x * t.y - q.y * t.x};
}
inline Quat Inverse(Quat q) {
  return {-q.x, -q.y, -q.z, q.w};
}
inline Quat Multiply(Quat a, Quat b) {
  return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
          a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
inline Pose Relative(Pose anchor, Pose pose) {
  return {Multiply(Inverse(anchor.orientation), pose.orientation),
          Rotate(Inverse(anchor.orientation),
                 {pose.position.x - anchor.position.x, pose.position.y - anchor.position.y,
                  pose.position.z - anchor.position.z})};
}

struct View {
  Pose eye;
  // Tangents of the runtime's asymmetric FOV, in OpenXR coordinates (+Y up, -Z forward).
  float left = -1, right = 1, up = 1, down = -1;
  float width = 1024, height = 1024;
  float metres_per_unit = 0.02f, distance = 1.5f;
  static constexpr float near_z = 0.05f;

  Vec3 ToEye(Vec3 world) const {
    return Rotate(Inverse(eye.orientation),
                  {world.x - eye.position.x, world.y - eye.position.y, world.z - eye.position.z});
  }
  // Reconstruct the captured camera-space point before the original f=128 projection.
  // zi is the original Z / 16384 (four units per 16.16 game unit). zi=0 is flat artwork.
  Vec3 GamePoint(float x, float y, float zi = 0) const {
    // Keep the entire original HUD/menu readable inside a typical eye FOV.
    if (zi <= 0)
      return {(x - 192) / 128 * distance * 0.6f, -(y - 120) / 128 * distance * 0.6f, -distance};
    const float z = zi * 0.25f * metres_per_unit;
    return {(x - 192) / 128 * z, -(y - 120) / 128 * z, -z - distance};
  }
  Vec3 CameraPoint(float x, float y, float zi = 0) const {
    return ToEye(GamePoint(x, y, zi));
  }
  bool Project(Vec3 p, float& x, float& y) const {
    if (p.z > -near_z + 0.000001f)
      return false;
    const float tx = p.x / -p.z, ty = p.y / -p.z;
    x = (tx - left) / (right - left) * width;
    y = (up - ty) / (up - down) * height;
    return std::isfinite(x) && std::isfinite(y);
  }
};

inline Vec3 Lerp(Vec3 a, Vec3 b, float t) {
  return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
}
}  // namespace stereo
