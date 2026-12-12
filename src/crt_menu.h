// crt_menu.h - the CRT section of the settings menu, the same in every game that has the CRT looks (crt.h).
#pragma once
#include "menu.h"

namespace crt_menu {

// Adds the CRT section: the look (Off / CRT+, and CRT++ when max_mode is 2) and its sliders (the CRT++ ones only
// with CRT++). def = the look when the setting is missing; max_mode / def as given to crt::SetModeDefault.
// key: the look's setting (native T2K's Original has its own; the sliders are shared).
void Add(menu::Page& p, int max_mode, int def, const char* key = "crt");

// A CRT setting's default: the shared one (the owner's tuning on the ST), or the game's own when it chose a set.
// crt.cpp, the menu and native T2K's CRT all read their defaults through this.
double Default(const char* key, double shared);
// T2K (t2k.exe and t2k_native.exe, one settings file): the owner's Remaster CRT++ tune (2026-12-08). Call at start.
void UseT2kDefaults();

}  // namespace crt_menu
