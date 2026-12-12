// controls.cpp - see controls.h.
#include "controls.h"

#include "settings.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace controls {
namespace {

struct Button {
  const char* key;    // settings: bind_<key>
  const char* name;
};

const Button kButtons[kButtonCount] = {
    {"a", "A"},   {"b", "B"},   {"x", "X"},   {"y", "Y"},         {"lb", "LB"},           {"rb", "RB"},
    {"lt", "LT"}, {"rt", "RT"}, {"start", "Start"}, {"ls", "L-stick click"}, {"rs", "R-stick click"},
};

std::vector<FnDef> g_fns = {{"none", "None"}};
int g_defaults[kButtonCount] = {};

std::string Key(int b) { return std::string("bind_") + kButtons[b].key; }

}  // namespace

void Setup(const std::vector<FnDef>& fns, const int (&defaults)[kButtonCount]) {
  g_fns = {{"none", "None"}};
  g_fns.insert(g_fns.end(), fns.begin(), fns.end());
  for (int b = 0; b < kButtonCount; ++b) g_defaults[b] = defaults[b] >= 0 && defaults[b] < FnCount() ? defaults[b] : 0;
}

int FnCount() { return int(g_fns.size()); }
const char* FnName(int f) { return f >= 0 && f < FnCount() ? g_fns[f].name : "?"; }
const char* ButtonName(int b) { return kButtons[b].name; }

int FnOf(int b) {
  std::string v = settings::Str(Key(b), g_fns[g_defaults[b]].key);
  for (int f = 0; f < FnCount(); ++f)
    if (v == g_fns[f].key) return f;
  return 0;
}

std::string ButtonsFor(int f) {
  std::string out;
  for (int b = 0; b < kButtonCount; ++b)
    if (FnOf(b) == f) out += (out.empty() ? "" : ", ") + std::string(kButtons[b].name);
  return out.empty() ? "-" : out;
}

uint32_t KeyBits();

uint32_t Held(SDL_Gamepad* pad) {
  if (!pad) return KeyBits();
  auto btn = [&](SDL_GamepadButton b) { return SDL_GetGamepadButton(pad, b); };
  auto trig = [&](SDL_GamepadAxis a) { return SDL_GetGamepadAxis(pad, a) > 12000; };
  bool on[kButtonCount] = {
      btn(SDL_GAMEPAD_BUTTON_SOUTH),          btn(SDL_GAMEPAD_BUTTON_EAST),
      btn(SDL_GAMEPAD_BUTTON_WEST),           btn(SDL_GAMEPAD_BUTTON_NORTH),
      btn(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER),  btn(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER),
      trig(SDL_GAMEPAD_AXIS_LEFT_TRIGGER),    trig(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER),
      btn(SDL_GAMEPAD_BUTTON_START),          btn(SDL_GAMEPAD_BUTTON_LEFT_STICK),
      btn(SDL_GAMEPAD_BUTTON_RIGHT_STICK),
  };
  uint32_t m = KeyBits();
  for (int b = 0; b < kButtonCount; ++b)
    if (on[b]) m |= 1u << b;
  return m;
}

bool FnHeld(uint32_t held, int f) {
  if (f > 0 && f + kKeyBit < 32 && (held >> (f + kKeyBit) & 1)) return true;
  for (int b = 0; b < kButtonCount; ++b)
    if ((held >> b & 1) && FnOf(b) == f) return true;
  return false;
}

void Assign(int f, int b) { settings::Save(Key(b), g_fns[FnOf(b) == f ? 0 : f].key); }

void ResetDefaults() {
  for (int b = 0; b < kButtonCount; ++b) settings::Save(Key(b), g_fns[g_defaults[b]].key);
}

// ---- keyboard
namespace {
std::vector<std::string> g_key_defaults;   // per function (index 0 unused)
const char* const kDirKeys[kDirCount] = {"move_left", "move_right", "move_up", "move_down"};
const char* const kDirNames[kDirCount] = {"Move left", "Move right", "Move up", "Move down"};
const char* const kDirDefaults[kDirCount] = {"Left", "Right", "Up", "Down"};

bool SdlKeyReader(SDL_Scancode k) {
  int n = 0;
  const bool* keys = SDL_GetKeyboardState(&n);
  return keys && k > 0 && k < n && keys[k];
}
KeyReader g_reader = &SdlKeyReader;

// Tests: CONTROLS_TEST_KEYS="F, Right" - these keys read as held (no real keyboard, no window focus needed), all the
// time or with CONTROLS_TEST_MS=from-to between those times.
bool TestHeld(SDL_Scancode k);
bool Down(SDL_Scancode k) { return g_reader(k) || TestHeld(k); }

// A setting's key list: "Z, Space" -> scancodes (parsed once per distinct text).
const std::vector<SDL_Scancode>& Parse(const std::string& text) {
  static std::vector<std::pair<std::string, std::vector<SDL_Scancode>>> cache;
  for (auto& c : cache)
    if (c.first == text) return c.second;
  std::vector<SDL_Scancode> out;
  size_t at = 0;
  while (at <= text.size()) {
    size_t end = text.find(',', at);
    if (end == std::string::npos) end = text.size();
    std::string name = text.substr(at, end - at);
    while (!name.empty() && name.front() == ' ') name.erase(0, 1);
    while (!name.empty() && name.back() == ' ') name.pop_back();
    if (!name.empty()) {
      const SDL_Scancode k = SDL_GetScancodeFromName(name.c_str());
      if (k != SDL_SCANCODE_UNKNOWN && k != SDL_SCANCODE_ESCAPE) out.push_back(k);
    }
    at = end + 1;
  }
  if (cache.size() > 64) cache.clear();
  cache.emplace_back(text, std::move(out));
  return cache.back().second;
}

std::string SettingKey(int f) {   // f > 0: a function; f < 0: direction -1 - f
  return f > 0 ? std::string("key_") + g_fns[f].key : std::string("key_") + kDirKeys[-1 - f];
}
std::string DefaultKeys(int f) {
  if (f < 0) return kDirDefaults[-1 - f];
  return f < int(g_key_defaults.size()) ? g_key_defaults[f] : "";
}
const std::vector<SDL_Scancode>& KeysOf(int f) { return Parse(settings::Str(SettingKey(f), DefaultKeys(f))); }
bool AnyDown(int f) {
  for (SDL_Scancode k : KeysOf(f))
    if (Down(k)) return true;
  return false;
}
bool TestHeld(SDL_Scancode k) {
  static const char* e = std::getenv("CONTROLS_TEST_KEYS");
  if (!e) return false;
  // CONTROLS_TEST_MS=from-to: only then (ms since SDL started); from-to/period: pressed for to - from, every period.
  static double from = 0, to = 1e18, period = 0;
  static const bool timed = std::getenv("CONTROLS_TEST_MS") &&
                            std::sscanf(std::getenv("CONTROLS_TEST_MS"), "%lf-%lf/%lf", &from, &to, &period) >= 2;
  const double now = double(SDL_GetTicks());
  if (timed && now < from) return false;
  if (timed && period > 0 && std::fmod(now - from, period) > to - from) return false;
  if (timed && period <= 0 && now > to) return false;
  for (SDL_Scancode t : Parse(e))
    if (t == k) return true;
  return false;
}
std::string Names(int f) {
  std::string out;
  for (SDL_Scancode k : KeysOf(f)) {
    const char* n = SDL_GetScancodeName(k);
    if (n && *n) out += (out.empty() ? "" : ", ") + std::string(n);
  }
  return out.empty() ? "-" : out;
}
}  // namespace

uint32_t KeyBits() {
  uint32_t m = 0;
  for (int f = 1; f < FnCount() && f + kKeyBit < 32; ++f)
    if (AnyDown(f)) m |= 1u << (f + kKeyBit);
  return m;
}

void SetupKeys(const std::vector<const char*>& fn_keys) {
  g_key_defaults.assign(1, "");
  for (const char* k : fn_keys) g_key_defaults.push_back(k ? k : "");
}
void SetKeyReader(KeyReader r) { g_reader = r ? r : &SdlKeyReader; }
bool KeyDown(SDL_Scancode k) { return Down(k); }
bool DirHeld(int dir) { return dir >= 0 && dir < kDirCount && AnyDown(-1 - dir); }
const char* DirName(int dir) { return dir >= 0 && dir < kDirCount ? kDirNames[dir] : "?"; }
std::string KeysFor(int f) { return f > 0 && f < FnCount() ? Names(f) : "-"; }
std::string DirKeysFor(int dir) { return dir >= 0 && dir < kDirCount ? Names(-1 - dir) : "-"; }

void AssignKey(int f, SDL_Scancode k) {
  if (k == SDL_SCANCODE_UNKNOWN || k == SDL_SCANCODE_ESCAPE || f == 0 || f >= FnCount() || f < -kDirCount) return;
  std::vector<SDL_Scancode> keys = KeysOf(f);
  bool had = false;
  for (size_t i = 0; i < keys.size(); ++i)
    if (keys[i] == k) { keys.erase(keys.begin() + i); had = true; break; }
  if (!had) keys.push_back(k);
  std::string text;
  for (SDL_Scancode x : keys) text += (text.empty() ? "" : ", ") + std::string(SDL_GetScancodeName(x));
  settings::Save(SettingKey(f), text);
}

void ResetKeys() {
  for (int f = 1; f < FnCount(); ++f) settings::Save(SettingKey(f), DefaultKeys(f));
  for (int d = 0; d < kDirCount; ++d) settings::Save(SettingKey(-1 - d), DefaultKeys(-1 - d));
}

SDL_Scancode NewKey() {
  static bool was[SDL_SCANCODE_COUNT] = {};
  SDL_Scancode found = SDL_SCANCODE_UNKNOWN;
  for (int k = SDL_SCANCODE_A; k < SDL_SCANCODE_COUNT; ++k) {
    const bool down = Down(SDL_Scancode(k));
    if (down && !was[k] && found == SDL_SCANCODE_UNKNOWN && k != SDL_SCANCODE_ESCAPE &&
        SDL_GetScancodeName(SDL_Scancode(k))[0])
      found = SDL_Scancode(k);
    was[k] = down;
  }
  return found;
}

}  // namespace controls
