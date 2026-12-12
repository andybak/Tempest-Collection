#include "stereo_draw.h"
#include <cstdio>
#include <cstdlib>

static void Require(bool ok, const char* message) {
  if (!ok) {
    std::fprintf(stderr, "stereo: %s\n", message);
    std::exit(1);
  }
}
static bool Close(float a, float b) {
  return std::fabs(a - b) < 0.001f;
}
int main() {
  stereo::View left, right;
  left.eye.position.x = -0.032f;
  right.eye.position.x = 0.032f;
  float lx, ly, rx, ry;
  auto point = left.GamePoint(192, 120, 200);
  Require(left.Project(left.ToEye(point), lx, ly) && right.Project(right.ToEye(point), rx, ry),
          "front point must project");
  Require(lx > rx && Close(ly, ry), "parallel eye poses must produce the correct stereo disparity");
  float near_l, near_r, unused;
  left.Project(left.CameraPoint(192, 120, 40), near_l, unused);
  right.Project(right.CameraPoint(192, 120, 40), near_r, unused);
  Require(near_l - near_r > lx - rx, "closer geometry must have greater disparity");
  Require(!left.Project({0, 0, 1}, lx, ly), "points behind the eye must be rejected");
  stereo::View asymmetric;
  asymmetric.left = -0.7f;
  asymmetric.right = 1.3f;
  asymmetric.Project({0, 0, -2}, lx, ly);
  Require(Close(lx, asymmetric.width * 0.35f), "asymmetric FOV must preserve the optical centre");
  stereo::View turned;
  turned.eye.orientation = {0, std::sin(0.785398163f), 0, std::cos(0.785398163f)};
  Require(turned.Project(turned.ToEye({-2, 0, 0}), lx, ly) && Close(lx, turned.width / 2) &&
              Close(ly, turned.height / 2),
          "head rotation must turn the view, with the OpenXR coordinate convention");
  stereo::View moved;
  moved.eye.position.x = 0.1f;
  moved.Project(moved.ToEye({0, 0, -2}), lx, ly);
  Require(lx < moved.width / 2, "moving the head right must move stationary scenery left");
  stereo::Pose anchor{{0, std::sin(0.4f), 0, std::cos(0.4f)}, {1, 2, 3}};
  auto relative = stereo::Relative(anchor, anchor);
  Require(Close(relative.position.x, 0) && Close(relative.position.y, 0) && Close(relative.position.z, 0) &&
              Close(relative.orientation.w, 1),
          "recentering must remove the anchor pose");
  std::vector<SDL_Vertex> vertices;
  stereo::Vertex a{{-0.1f, 0, -1}, {1, 0, 0, 1}}, b{{0.1f, 0, -1}, {0, 1, 0, 1}},
      c{{0, 0.1f, 1}, {0, 0, 1, 1}};
  stereo::AppendTriangle(asymmetric, a, b, c, vertices);
  Require(!vertices.empty(), "a triangle crossing the near plane must be clipped, not discarded");
  for (auto v : vertices)
    Require(std::isfinite(v.position.x) && std::isfinite(v.position.y) && v.position.x >= -0.01f &&
                v.position.x <= asymmetric.width + 0.01f && v.position.y >= -0.01f &&
                v.position.y <= asymmetric.height + 0.01f,
            "clipped vertices must remain within the frustum");
  vertices.clear();
  a.p.z = b.p.z = c.p.z = 1;
  stereo::AppendTriangle(asymmetric, a, b, c, vertices);
  Require(vertices.empty(), "a fully hidden triangle must not draw");
  std::puts("stereo projection, disparity, recentering and clipping passed");
}
