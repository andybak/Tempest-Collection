#pragma once
#include <SDL3/SDL.h>
#include <memory>
#include <string>
#include "stereo_view.h"

namespace t2kvr {
struct Options {
  bool enabled = false, preview = false;
  float distance = 1.5f, metres_per_unit = 0.02f;
};

// Owns the OpenXR frame loop and eye targets; simulation remains in main.cpp.
class Presenter {
 public:
  Presenter();
  ~Presenter();
  bool Init(SDL_Renderer* renderer, const Options& options, std::string& error);
  bool Begin(bool& quit, std::string& error);
  bool Draw(SDL_Texture* flat_scene, SDL_Texture* overlay, unsigned frame_w, unsigned frame_h, bool flat_only,
            std::string& error);
  bool Focused() const;
  SDL_Gamepad* Gamepad() const;
  bool OwnsInputEvent(const SDL_Event& event) const;
  void Recenter();

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
}  // namespace t2kvr
