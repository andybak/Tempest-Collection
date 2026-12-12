#pragma once
#include "../stereo_view.h"
#include <array>

namespace sgstereo {
struct Matrix {
  float m[4][4]{};
  static Matrix Identity() {
    Matrix result;
    for (int i = 0; i < 4; ++i) result.m[i][i] = 1;
    return result;
  }
};
inline Matrix Multiply(const Matrix& a, const Matrix& b) {
  Matrix c;
  for (int r = 0; r < 4; ++r)
    for (int col = 0; col < 4; ++col)
      for (int k = 0; k < 4; ++k) c.m[r][col] += a.m[r][k] * b.m[k][col];
  return c;
}
inline bool Inverse(const Matrix& input, Matrix& result) {
  double work[4][8]{};
  for (int r = 0; r < 4; ++r)
    for (int c = 0; c < 4; ++c) {
      work[r][c] = input.m[r][c];
      work[r][c + 4] = r == c ? 1 : 0;
    }
  for (int c = 0; c < 4; ++c) {
    int pivot = c;
    for (int r = c + 1; r < 4; ++r)
      if (std::fabs(work[r][c]) > std::fabs(work[pivot][c])) pivot = r;
    if (std::fabs(work[pivot][c]) < 1e-12) return false;
    for (int k = 0; k < 8; ++k) std::swap(work[c][k], work[pivot][k]);
    const double divisor = work[c][c];
    for (int k = 0; k < 8; ++k) work[c][k] /= divisor;
    for (int r = 0; r < 4; ++r)
      if (r != c) {
        const double f = work[r][c];
        for (int k = 0; k < 8; ++k) work[r][k] -= f * work[c][k];
      }
  }
  for (int r = 0; r < 4; ++r)
    for (int c = 0; c < 4; ++c) result.m[r][c] = float(work[r][c + 4]);
  return true;
}
inline Matrix FromD3DX(const float* row_vector_matrix) {
  Matrix result;
  for (int r = 0; r < 4; ++r)
    for (int c = 0; c < 4; ++c) result.m[r][c] = row_vector_matrix[c * 4 + r];
  return result;
}
// For an affine world/view transform, MVP row 2 = A * row 3 + (0,0,0,B).
// A and B identify the projection independently of the object's scale/rotation/translation.
inline bool MatchesWorldProjection(const Matrix& mvp, const Matrix& projection) {
  if (std::fabs(projection.m[0][0]) < 1e-6f || std::fabs(projection.m[1][1]) < 1e-6f ||
      std::fabs(projection.m[3][2] - 1) > 1e-5f)
    return false;
  const float a = projection.m[2][2], b = projection.m[2][3];
  float size = 1;
  for (int c = 0; c < 4; ++c) size = std::max(size, std::fabs(mvp.m[2][c]));
  for (int c = 0; c < 4; ++c) {
    const float expected = a * mvp.m[3][c] + (c == 3 ? b : 0);
    if (std::fabs(mvp.m[2][c] - expected) > size * 0.00002f) return false;
  }
  return true;
}
inline Matrix EyeCorrection(const Matrix& inverse_game_projection, const stereo::View& view) {
  Matrix eye_view = Matrix::Identity();
  const auto inv = stereo::Inverse(view.eye.orientation);
  const auto x = stereo::Rotate(inv, {1, 0, 0}), y = stereo::Rotate(inv, {0, 1, 0}),
             z = stereo::Rotate(inv, {0, 0, 1});
  const auto t = stereo::Rotate(inv, {-view.eye.position.x, -view.eye.position.y, -view.eye.position.z});
  eye_view.m[0][0] = x.x;
  eye_view.m[0][1] = y.x;
  eye_view.m[0][2] = z.x;
  eye_view.m[0][3] = t.x;
  eye_view.m[1][0] = x.y;
  eye_view.m[1][1] = y.y;
  eye_view.m[1][2] = z.y;
  eye_view.m[1][3] = t.y;
  eye_view.m[2][0] = x.z;
  eye_view.m[2][1] = y.z;
  eye_view.m[2][2] = z.z;
  eye_view.m[2][3] = t.z;
  Matrix place = Matrix::Identity();
  place.m[0][0] = place.m[1][1] = view.metres_per_unit;
  place.m[2][2] = -view.metres_per_unit;
  place.m[2][3] = -view.distance;
  Matrix projection;
  projection.m[0][0] = 2 / (view.right - view.left);
  projection.m[0][2] = (view.right + view.left) / (view.right - view.left);
  projection.m[1][1] = 2 / (view.up - view.down);
  projection.m[1][2] = (view.up + view.down) / (view.up - view.down);
  constexpr float near_z = 0.05f, far_z = 1000;
  projection.m[2][2] = far_z / (near_z - far_z);
  projection.m[2][3] = near_z * far_z / (near_z - far_z);
  projection.m[3][2] = -1;
  Matrix correction = Multiply(Multiply(Multiply(projection, eye_view), place), inverse_game_projection);
  // SG's particle shader uses un-divided clip Z for point size. Preserve game-unit magnitudes;
  // scaling all homogeneous coordinates together leaves position and normalized depth unchanged.
  for (auto& row : correction.m)
    for (float& value : row) value /= view.metres_per_unit;
  return correction;
}
// Map the original homogeneous screen coordinates onto a stationary panel. Keeping W
// preserves perspective-correct UV interpolation; original screen depth is discarded.
inline bool IsOverlayProjection(const Matrix& projection) {
  // Captured UI frustum, distinct from the negative-Y scene/effect cameras.
  return projection.m[1][1] < 0 && std::fabs(projection.m[2][2] - 1.025f) < 0.00001f &&
         std::fabs(projection.m[2][3] + 102.5f) < 0.005f;
}
inline Matrix HudCorrection(const stereo::View& view, float aspect, float fixed_distance = 0) {
  auto panel = view;
  if (fixed_distance > 0) panel.distance = fixed_distance;
  Matrix plane;
  plane.m[0][0] = panel.distance * 0.9f / panel.metres_per_unit;
  plane.m[1][1] = plane.m[0][0] / aspect;
  plane.m[3][3] = 1;
  return EyeCorrection(plane, panel);
}
// Reproject a previous eye image into the current eye. Rotation is exact for all
// depths; positional parallax uses a plane at the previous viewing distance.
inline Matrix ImageReprojection(const stereo::View& previous, const stereo::View& current) {
  Matrix result;
  result.m[2][2] = 1;
  const float px = 2 / (previous.right - previous.left), py = 2 / (previous.up - previous.down);
  const float po_x = (previous.right + previous.left) / (previous.right - previous.left);
  const float po_y = (previous.up + previous.down) / (previous.up - previous.down);
  const float cx = 2 / (current.right - current.left), cy = 2 / (current.up - current.down);
  const float co_x = (current.right + current.left) / (current.right - current.left);
  const float co_y = (current.up + current.down) / (current.up - current.down);
  for (int column : {0, 1, 3}) {
    const float w = column == 3 ? 1.0f : 0.0f;
    const stereo::Vec3 ray{((column == 0 ? 1.0f : 0.0f) + po_x * w) / px,
                           ((column == 1 ? 1.0f : 0.0f) + po_y * w) / py, -w};
    auto world = stereo::Rotate(previous.eye.orientation, ray);
    world.x += (previous.eye.position.x - current.eye.position.x) * w / previous.distance;
    world.y += (previous.eye.position.y - current.eye.position.y) * w / previous.distance;
    world.z += (previous.eye.position.z - current.eye.position.z) * w / previous.distance;
    world.z += (previous.distance - current.distance) * w / previous.distance;
    const auto eye = stereo::Rotate(stereo::Inverse(current.eye.orientation), world);
    result.m[0][column] = cx * eye.x + co_x * eye.z;
    result.m[1][column] = cy * eye.y + co_y * eye.z;
    result.m[3][column] = -eye.z;
  }
  return result;
}
}  // namespace sgstereo
