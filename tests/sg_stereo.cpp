#include "sg/stereo_camera.h"
#include "sg/placement.h"
#include <cstdio>
#include <cstdlib>
static void Require(bool ok, const char* message) {
  if (!ok) {
    std::fprintf(stderr, "SG stereo: %s\n", message);
    std::exit(1);
  }
}
static std::array<float, 4> Transform(const sgstereo::Matrix& m, std::array<float, 4> p) {
  std::array<float, 4> q{};
  for (int r = 0; r < 4; ++r)
    for (int c = 0; c < 4; ++c) q[r] += m.m[r][c] * p[c];
  return q;
}
int main() {
  sgstereo::Placement placement;
  for (int i = 0; i < 30; ++i) placement.Move(1, -1, 1.0f / 60);
  Require(std::fabs(placement.distance - 0.6f) < 0.0001f && std::fabs(placement.height - 0.4f) < 0.0001f,
          "right stick must move the play area closer and higher at the configured speed");
  placement.Move(0, 0, 0.05f);
  Require(std::fabs(placement.distance - 0.6f) < 0.0001f, "neutral stick must hold placement");
  // A captured D3DX LH projection, transposed into the shader's column-vector convention.
  const float d3dx[16] = {1.5625f, 0, 0, 0, 0, 1.5625f, 0, 0, 0, 0, 1.0415628f, 1, 0, 0, -416.625122f, 0};
  const auto projection = sgstereo::FromD3DX(d3dx);
  sgstereo::Matrix inverse;
  Require(sgstereo::Inverse(projection, inverse), "game projection must invert");
  auto affine = sgstereo::Matrix::Identity();
  affine.m[0][0] = 3;
  affine.m[1][1] = 2;
  affine.m[2][3] = 500;
  const auto mvp = sgstereo::Multiply(projection, affine);
  Require(sgstereo::MatchesWorldProjection(mvp, projection),
          "world matching must tolerate nonuniform model scale");
  auto other = projection;
  other.m[2][3] = -102.5f;
  Require(!sgstereo::MatchesWorldProjection(mvp, other), "UI projection must not match a world draw");
  stereo::View l, r;
  l.eye.position.x = -0.032f;
  r.eye.position.x = 0.032f;
  l.metres_per_unit = r.metres_per_unit = 0.002f;
  const auto left = sgstereo::Multiply(sgstereo::EyeCorrection(inverse, l), mvp);
  const auto right = sgstereo::Multiply(sgstereo::EyeCorrection(inverse, r), mvp);
  auto a = Transform(left, {0, 0, 0, 1}), b = Transform(right, {0, 0, 0, 1});
  Require(a[0] / a[3] > b[0] / b[3], "left and right eyes must have the correct disparity sign");
  Require(a[2] / a[3] >= 0 && a[2] / a[3] <= 1, "eye projection must use D3D depth in [0,1]");
  Require(a[3] > 100, "clip coordinates must remain in game units for legacy particle-size calculations");
  auto game = Transform(mvp, {0.4f, -0.2f, 0.3f, 1});
  auto camera = Transform(inverse, game);
  Require(std::fabs(camera[0] - 1.2f) < 0.001f && std::fabs(camera[1] + 0.4f) < 0.001f &&
              std::fabs(camera[2] - 500.3f) < 0.01f,
          "inverse projection must recover camera-space geometry");
  auto ui = projection;
  ui.m[1][1] = -ui.m[1][1];
  const auto ui_mvp = sgstereo::Multiply(ui, affine);
  Require(sgstereo::MatchesWorldProjection(ui_mvp, ui), "negative-Y HUD projection must be recognized");
  auto hud_view = l;
  hud_view.eye.position = {};
  const auto hud = sgstereo::HudCorrection(hud_view, 16.0f / 9);
  const auto centre = Transform(hud, {0, 0, 0, 1});
  const auto top = Transform(hud, {0, 1, 0, 1});
  Require(std::fabs(centre[0] / centre[3]) < 1e-5f && top[1] / top[3] > 0,
          "HUD plane must preserve original screen orientation");
  hud_view.eye.position.x = 0.2f;
  const auto shifted = Transform(sgstereo::HudCorrection(hud_view, 16.0f / 9), {0, 0, 0, 1});
  Require(shifted[0] / shifted[3] < -0.05f, "HUD must move relative to a moving head");
  const auto hud_left = Transform(sgstereo::HudCorrection(l, 16.0f / 9), {0, 0, 0, 1});
  const auto hud_right = Transform(sgstereo::HudCorrection(r, 16.0f / 9), {0, 0, 0, 1});
  Require(hud_left[0] / hud_left[3] > hud_right[0] / hud_right[3], "HUD plane must have stereo depth");
  auto previous = l;
  auto close_scene = l, far_scene = l;
  close_scene.distance = 0.2f;
  far_scene.distance = 3;
  const auto close_overlay = sgstereo::HudCorrection(close_scene, 16.0f / 9, 1.0f);
  const auto far_overlay = sgstereo::HudCorrection(far_scene, 16.0f / 9, 1.0f);
  for (int row = 0; row < 4; ++row) for (int col = 0; col < 4; ++col)
    Require(std::fabs(close_overlay.m[row][col] - far_overlay.m[row][col]) < 0.0001f,
            "overlay distance must stay fixed when right-stick scene distance changes");
  auto overlay_projection = projection;
  overlay_projection.m[1][1] = -0.3846154f;
  overlay_projection.m[2][2] = 1.025f;
  overlay_projection.m[2][3] = -102.5f;
  Require(sgstereo::IsOverlayProjection(overlay_projection) && !sgstereo::IsOverlayProjection(projection),
          "overlay placement must be distinguished from scene geometry");
  // CPU-generated ribbons supply already-divided clip XYZ, not model vertices.
  auto projected = Transform(projection, {0.5f, -0.2f, 500, 1});
  for (int c = 0; c < 3; ++c) projected[c] /= projected[3];
  projected[3] = 1;
  const auto ribbon = Transform(sgstereo::EyeCorrection(inverse, l), projected);
  const auto direct = Transform(sgstereo::Multiply(sgstereo::EyeCorrection(inverse, l), projection),
                                {0.5f, -0.2f, 500, 1});
  for (int c = 0; c < 3; ++c)
    Require(std::fabs(ribbon[c] / ribbon[3] - direct[c] / direct[3]) < 0.0001f,
            "CPU-projected grid vertices must retain camera-space depth and eye parallax");
  auto current = previous;
  auto stable = Transform(sgstereo::ImageReprojection(previous, current), {0.2f, -0.3f, 0, 1});
  Require(std::fabs(stable[0] / stable[3] - 0.2f) < 0.0001f &&
          std::fabs(stable[1] / stable[3] + 0.3f) < 0.0001f, "unchanged pose must preserve feedback pixels");
  current.eye.orientation = {0, std::sin(0.1f), 0, std::cos(0.1f)};
  auto turned = Transform(sgstereo::ImageReprojection(previous, current), {0, 0, 0, 1});
  Require(std::fabs(turned[0] / turned[3] - 2 * std::tan(0.2f) / (current.right - current.left)) < 0.0001f,
          "feedback must rotate with the world after a head turn");
  current = previous;
  current.eye.position.x += 0.2f;
  auto moved = Transform(sgstereo::ImageReprojection(previous, current), {0, 0, 0, 1});
  Require(moved[0] / moved[3] < 0, "feedback translation must oppose viewer motion");
  std::puts("SG camera, stereo HUD and feedback reprojection passed");
}
