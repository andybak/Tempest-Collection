// controls.h - pad button -> game function bindings (settings bind_<button> = <function key>), shared by every game
// program. Each game registers its own function list (Setup) before use; function 0 is always "none".
// Fixed, not remappable: the d-pad and left stick (movement / menus) and Back (settings menu).
// Keyboard (2026-12-04, a player asked for keyboard controls): each function can have keys as well (settings
// key_<function key> = "Z, Space", SDL key names), and so can the four movement directions (key_move_left ...). Held()
// reports keys as bits kKeyBit + function, so FnHeld sees a key like a bound button; DirHeld gives the movement keys.
// Fixed for the menus: arrows, Enter, Esc (Esc can't be bound).
#pragma once
#include <SDL3/SDL.h>
#include <cstdint>
#include <string>
#include <vector>

namespace controls {

constexpr int kButtonCount = 11;   // a b x y lb rb lt rt start ls rs

struct FnDef {
  const char* key;    // stored in the settings ("fire")
  const char* name;   // shown ("Superzapper")
};

// fns: the game's functions after "none" (index 1 on). defaults: per button (a b x y lb rb lt rt start ls rs) the
// function index, 0 = none.
void Setup(const std::vector<FnDef>& fns, const int (&defaults)[kButtonCount]);
int FnCount();                     // including "none"

const char* FnName(int f);
const char* ButtonName(int b);     // shown name ("RT")
int FnOf(int button);
std::string ButtonsFor(int f);     // "X, LT, RT" or "-"
uint32_t Held(SDL_Gamepad* pad);   // bit per button
bool FnHeld(uint32_t held, int f);
// Binds the button to the function; if it already was, unbinds it (so a second press removes a button).
void Assign(int f, int button);
void ResetDefaults();

// ---- keyboard
constexpr int kKeyBit = 16;        // Held(): bit kKeyBit + f = function f held on the keyboard (so at most 15 functions)
enum Dir { kLeft, kRight, kUp, kDown, kDirCount };
// Default keys per function (index 1 on, as in Setup; "" = none), e.g. {"Z", "X, Return"}; movement defaults to the
// arrows. Call after Setup.
void SetupKeys(const std::vector<const char*>& fn_keys);
// Where key states come from: SDL_GetKeyboardState by default (needs the program's SDL window); the TxK PC beta helper
// (inside the game, no SDL window) reads Windows' own.
using KeyReader = bool (*)(SDL_Scancode);
void SetKeyReader(KeyReader r);
bool KeyDown(SDL_Scancode k);
bool DirHeld(int dir);                // a movement key held
const char* DirName(int dir);         // "Move left"
std::string KeysFor(int f);           // "Z, Space" or "-"
std::string DirKeysFor(int dir);
// Binds the key to function f (f > 0) or movement direction -1 - f; a bound one is removed instead.
void AssignKey(int f, SDL_Scancode k);
void ResetKeys();
// The menu's key capture: a key pressed since the last call (Esc never), SDL_SCANCODE_UNKNOWN if none.
SDL_Scancode NewKey();

}  // namespace controls
