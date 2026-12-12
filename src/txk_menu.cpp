// txk_menu.cpp - see txk_menu.h.
#include "txk_menu.h"

#include "controls.h"
#include "pads.h"
#include "settings.h"
#include "lr_host.h"

#include <windows.h>

#include <algorithm>

namespace txk_menu {
namespace {

// The RetroPad button each controls:: function (VitaFn) presses (the core maps RetroPad B to Cross, A to Circle, Y to
// Square, X to Triangle).
const int kBit[kFnCount] = {-1, lr::B, lr::A, lr::Y, lr::X, lr::L, lr::R, lr::START, lr::SELECT};

const char* const kMouseActions[] = {"none", "cross", "circle", "square", "triangle", "l", "r", "start", "select", "touch"};

}  // namespace

const char* const kMouseKeys[kMouseButtons] = {"mouse_left", "mouse_right", "mouse_middle", "mouse_x1", "mouse_x2"};
const char* const kMouseDefaults[kMouseButtons] = {"cross", "r", "circle", "none", "none"};

double MouseRate() {
  static const bool wine = GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") != nullptr;
  return std::clamp(settings::Num("mouse", wine ? 0 : 1), 0.0, 5.0);
}

uint16_t VitaButton(int fn) { return fn > kNone && fn < kFnCount ? uint16_t(1u << kBit[fn]) : 0; }

int MouseAction(int i) {
  if (i < 0 || i >= kMouseButtons) return kNone;
  const std::string what = settings::Str(kMouseKeys[i], kMouseDefaults[i]);
  for (int a = 1; a <= kMouseTouch; ++a)
    if (what == kMouseActions[a]) return a;
  return kNone;
}

void Install(bool from_launcher) {
  // Xbox layout by position: A = Cross, B = Circle, X = Square, Y = Triangle, Start = Start. Back opens this menu, so
  // Select (TxK: options on the title, mode change on level select, quit from pause) moves to LB, as Tempest 4000 has
  // its quit there - and the game's prompts are rewritten to say LB (txk_main.cpp PatchPrompts). L (hold the claw and
  // wiggle it) and R (jump) go to the triggers: LT / RT.
  //                                             a       b        x        y          lb       rb     lt  rt  start   ls     rs
  const int defaults[controls::kButtonCount] = {kCross, kCircle, kSquare, kTriangle, kSelect, kNone, kL, kR, kStart, kNone, kNone};
  controls::Setup({{"cross", "Cross"}, {"circle", "Circle"}, {"square", "Square"}, {"triangle", "Triangle"},
                   {"l", "L"}, {"r", "R"}, {"start", "Start"}, {"select", "Select"}},
                  defaults);
  controls::SetupKeys({"Z", "X", "A", "S", "Q", "W", "Return", "Tab"});   // (the fixed keys before they could be bound)

  menu::SetAccent(80 / 255.f, 200 / 255.f, 1.f);   // the launcher's colour for this game (launcher_view.cpp kStyles)
  menu::Page p;
  p.Button("Resume", menu::kClose, true);
  p.Header("GAME");
  p.Choice("Volume", "volume", {"0", "0.25", "0.5", "0.75", "1", "1.25", "1.5"},
           {"Off", "25%", "50%", "75%", "100%", "125%", "150%"})->def_value = "1";
  p.Button("Restart the game", kRestart, true);
  // TxK's high scores carry the account's name (it asks for the PSN ID; txk_main.cpp SetPlayerName, SyncBoards).
  p.Text("Player name (high scores)", "player_name", kDefaultPlayerName, 16, kPlayerName);
  p.Header("CONTROLS");
  p.Choice("Controller", "controller", {"auto"}, {"Any (last used)"})->refresh = pads::FillChoice;
  // The game's button prompts name the pad buttons the Vita's are on (txk_main.cpp PatchPrompts): Xbox names, or
  // PlayStation ones (the Cross / Circle / Square / Triangle symbols, L1 / R1 / L2 / R2).
  p.Choice("Button prompts", "button_prompts", {"xbox", "playstation"}, {"Xbox (A B LB LT)", "PlayStation (Cross L1 L2)"});
  p.Binds();
  // A USB spinner / trackball / mouse turns the claw, with the pad (txk_main.cpp MouseClaw). The cursor is caught while
  // it is on (Esc / Back opens this menu and lets it go). Off (0), mouse 1 touches the screen where it points, as before.
  p.Header("SPINNER / MOUSE");
  p.Number("Spinner / mouse (0 = off)", "mouse", 0, 5, 0.05, "%.2fx",
           GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") ? 0 : 1);
  auto mouse_on = [] { return MouseRate() > 0; };
  p.Choice("  Spinner direction", "mouse_reverse", {"0", "1"}, {"Normal", "Reversed"})->when = mouse_on;
  p.Choice("  Top speed", "mouse_speed", {"15", "30", "45", "60", "90", "0"},
           {"15 lanes/s", "30 lanes/s", "45 lanes/s", "60 lanes/s", "90 lanes/s", "Unlocked"})->def_value = "0";
  p.items.back().when = mouse_on;
  static const char* const kLabels[kMouseButtons] = {"  Mouse 1 (left)", "  Mouse 2 (right)", "  Mouse 3 (middle)",
                                                     "  Mouse 4 (side, back)", "  Mouse 5 (side, forward)"};
  for (int i = 0; i < kMouseButtons; ++i) {
    p.Choice(kLabels[i], kMouseKeys[i], {"cross", "r", "circle", "l", "square", "triangle", "start", "select", "touch", "none"},
             {"Fire (Cross)", "Jump (R)", "Supertapper (Circle)", "Hold (L)", "Square", "Triangle", "Start", "Select",
              "Touch the screen", "Nothing"})
        ->def_value = kMouseDefaults[i];
    p.items.back().when = mouse_on;
  }
  p.Header("PICTURE");
  p.Button("Fullscreen", menu::kToggleFullscreen);
  p.Choice("Internal resolution (restart the game to apply)", "vita3k_resolution_multiplier", {"1", "2", "3", "4"},
           {"1x 960x544", "2x 1920x1088", "3x 2880x1632", "4x 3840x2176"});
  p.Choice("Texture filtering (anisotropic)", "vita3k_anisotropic_filtering", {"1", "2", "4", "8", "16"},
           {"Off", "2x", "4x", "8x", "16x"});
  p.Choice("Picture scaling", "picture_filter", {"smooth", "sharp"}, {"Smooth (bilinear)", "Sharp pixels"});
  p.Header("");
  p.ResetAll();
  p.Button(from_launcher ? "Return to launcher" : "Quit", menu::kQuit, true);
  menu::SetPage("TxK - SETTINGS", std::move(p));
}

uint16_t VitaButtons(uint32_t held) {
  uint16_t b = 0;
  for (int f = kCross; f < kFnCount; ++f)
    if (controls::FnHeld(held, f)) b |= uint16_t(1u << kBit[f]);
  return b;
}

int PadButtonFor(int fn) {
  for (int b = 0; b < controls::kButtonCount; ++b)
    if (controls::FnOf(b) == fn) return b;
  return -1;
}

}  // namespace txk_menu
