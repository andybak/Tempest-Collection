#pragma once
#include <SDL3/SDL.h>
#include <array>
#include <vector>
#include "stereo_view.h"

namespace stereo {
struct Vertex {
  Vec3 p;
  SDL_FColor colour;
  SDL_FPoint uv{};
};
inline Vertex Lerp(Vertex a, Vertex b, float t) {
  return {Lerp(a.p, b.p, t),
          {a.colour.r + (b.colour.r - a.colour.r) * t, a.colour.g + (b.colour.g - a.colour.g) * t,
           a.colour.b + (b.colour.b - a.colour.b) * t, a.colour.a + (b.colour.a - a.colour.a) * t},
          {a.uv.x + (b.uv.x - a.uv.x) * t, a.uv.y + (b.uv.y - a.uv.y) * t}};
}
inline float PlaneDistance(const View& v, Vec3 p, int plane) {
  switch (plane) {
    case 0:
      return -p.z - View::near_z;
    case 1:
      return p.x + v.left * p.z;
    case 2:
      return -v.right * p.z - p.x;
    case 3:
      return -v.up * p.z - p.y;
    default:
      return p.y + v.down * p.z;
  }
}
inline void AppendTriangle(const View& view, Vertex a, Vertex b, Vertex c, std::vector<SDL_Vertex>& out) {
  std::array<Vertex, 12> poly{a, b, c}, clipped{};
  size_t count = 3;
  for (int plane = 0; plane < 5 && count; ++plane) {
    size_t next_count = 0;
    Vertex prev = poly[count - 1];
    float dp = PlaneDistance(view, prev.p, plane);
    for (size_t i = 0; i < count; ++i) {
      Vertex cur = poly[i];
      float dc = PlaneDistance(view, cur.p, plane);
      if ((dp >= 0) != (dc >= 0))
        clipped[next_count++] = Lerp(prev, cur, dp / (dp - dc));
      if (dc >= 0)
        clipped[next_count++] = cur;
      prev = cur;
      dp = dc;
    }
    poly.swap(clipped);
    count = next_count;
  }
  auto projected = [&](Vertex v) {
    float x = 0, y = 0;
    view.Project(v.p, x, y);
    return SDL_Vertex{{x, y}, v.colour, v.uv};
  };
  for (size_t i = 1; i + 1 < count; ++i) {
    out.push_back(projected(poly[0]));
    out.push_back(projected(poly[i]));
    out.push_back(projected(poly[i + 1]));
  }
}

// Tessellation approximates perspective texture interpolation under head rotation.
inline void DrawPanel(SDL_Renderer* renderer, SDL_Texture* texture, const View& view,
                      SDL_FRect bounds = {32, 0, 320, 240}) {
  if (!texture)
    return;
  std::vector<SDL_Vertex> vertices;
  constexpr int cols = 24, rows = 18;
  vertices.reserve(cols * rows * 6);
  auto point = [&](int x, int y) {
    const float u = float(x) / cols, v = float(y) / rows;
    return Vertex{view.CameraPoint(bounds.x + u * bounds.w, bounds.y + v * bounds.h), {1, 1, 1, 1}, {u, v}};
  };
  for (int y = 0; y < rows; ++y)
    for (int x = 0; x < cols; ++x) {
      auto a = point(x, y), b = point(x + 1, y), c = point(x, y + 1), d = point(x + 1, y + 1);
      AppendTriangle(view, a, b, c, vertices);
      AppendTriangle(view, b, d, c, vertices);
    }
  if (!vertices.empty())
    SDL_RenderGeometry(renderer, texture, vertices.data(), int(vertices.size()), nullptr, 0);
}
}  // namespace stereo
