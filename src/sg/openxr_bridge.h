#pragma once
#include "../stereo_view.h"
#include "gamepad_state.h"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace sgstereo {
class OpenXRBridge {
 public:
  OpenXRBridge();
  ~OpenXRBridge();
  bool Init(unsigned width, unsigned height, void (*logger)(const char*, ...),
            const std::vector<std::string>& disabled_layers, std::string& error);
  bool Begin(bool& render, bool& quit, std::string& error);
  const stereo::View& Eye(unsigned eye) const;
  bool Upload(unsigned eye, const void* bgra, unsigned pitch, std::string& error);
  bool End(std::string& error);
  unsigned Width() const;
  unsigned Height() const;
  const std::string& RuntimeName() const;
  void Recenter();
  bool ReadGamepad(GamepadState& state);

 private:
  struct Impl;
  std::unique_ptr<Impl> p_;
};
}  // namespace sgstereo
