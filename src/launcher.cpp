// launcher.cpp - Tempest Collection: the game picker (tempest.exe).
//
// Each game is its own program (t2k.exe, t3k.exe, ...) started as a separate process: the emulators keep a lot of
// global state, so separate processes keep them independent and a crash in one game cannot take the others down.
// While a game runs the launcher stays underneath it (fullscreen, showing "Starting ..."), so no desktop shows between
// the two; the game's window is handed the foreground when it appears (and once more after it goes fullscreen), and
// the launcher comes back to the front when the game quits (as the Minotaur Project launcher does).
//
// The look (src/launcher_view.cpp, from tools/launcher_mockup): portrait cover panels scrolled left / right, each
// game's logo and moving background; the art in art\ next to the program (play folder) or the repo's art\panels\
// (tools/launcher_art.py; never in git).
// userdata\launcher_settings.txt: fullscreen.
// --shot=<file.bmp> saves the 90th frame and exits (tests); --autostart=N starts game N at once and logs the focus
// hand-over on stderr (tests); --select=N starts with entry N selected. Test environment: LAUNCHER_FAKE_WINE=1 (act as
// under Proton), LAUNCHER_PROC_DIR (instead of Z:\proc), LAUNCHER_DRY_URL=1 (don't open steam:// links),
// LAUNCHER_NO_REGISTRY=1 + STEAM_COMPAT_CLIENT_INSTALL_PATH + LAUNCHER_LINUX_DRIVE (the Deck's Steam lookup).
// --steam-button presses Y at start (logs the result); LAUNCHER_STEAM_NOT_RUNNING=1 never closes the real Steam (tests).
// Steam entries say what to do when not set up: buy / install (A opens the store page), a missing helper, or on the
// Deck the launch option to add (read from Steam's localconfig.vdf; Steam rewrites it, so we can't set it).
// Keys: Left / Right (d-pad, left stick) choose, Up / Down the variant (Space Giraffe: Acid / Nuxx; TxK: PS Vita / the 2015 PC beta / its VR mode), Enter / A start,
// Y (keyboard S) adds the collection to Steam with its library art (Steam is closed for it and started again), or
// when it is in Steam already (always on the Deck) writes the art (steam_shortcut.cpp). F11 fullscreen, Esc / B quit. Steam games: Tempest 4000; Space Giraffe (the helper d3d9.dll is copied next to the game
// and its flavour written to sg_helper.txt there before Steam starts it).
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <map>
#include <memory>
#include <mutex>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <tuple>
#include <vector>

#include "launcher_sound.h"
#include "launcher_view.h"
#include "menu.h"
#include "steam_shortcut.h"
#include "settings.h"
#include "t3k_compress.h"
#include "vita_pkg.h"

namespace fs = std::filesystem;

namespace {

const char kDefaults[] =
    "# Tempest Collection launcher settings (key = value; '#' starts a comment).\n"
    "\n"
    "# 1 = start fullscreen (F11 toggles and remembers).\n"
    "fullscreen = 1\n"
    "\n"
    "# Space Giraffe flavour: acid or nuxx (UP / DOWN on its entry changes and remembers).\n"
    "sg_flavour = acid\n"
    "\n"
    "# TxK: vita (the PS Vita game in Vita3K), pc (the January 2015 PC beta, the Oculus demo opened up to the full\n"
    "# game and 2D play by Frogacuda's TxKLauncher) or vr (the PC beta in a VR headset, through OpenXR: SteamVR,\n"
    "# Meta Quest Link ...). UP / DOWN on its entry changes it when the beta is there (vr: when a headset runtime is).\n"
    "txk_version = vita\n"
    "\n"
    "# Tempest 2000: jaguar (the cartridge in Virtual Jaguar, with our remaster renderer: t2k.exe), native\n"
    "# (Frogacuda's native reconstruction: t2k_native.exe) or t2500 (TEMPEST 2500: native with Jeff Minter's VLM-1\n"
    "# light synth in place of the stars; needs VirtualLightMachine.jag). UP / DOWN on its entry changes it.\n"
    "t2k_version = native\n"
    "\n"
    "# Tempest 3000's disc: 1 = on starting it, offer to compress the .iso (743 MB -> ~196 MB), then to delete the\n"
    "# .iso; answering no sets these to 0 (never asked again; t3k.exe plays the compressed disc when it is there).\n"
    "t3k_offer_compress = 1\n"
    "t3k_offer_delete = 1\n"
    "\n"
    "# Sound (the settings menu: Back / Esc): every game's volume, 0 .. 1.5, 1 = the collection's normal level (read\n"
    "# by the games when they start);\n"
    "# 1 = every game at the same loudness (each one's gain measured once; 0 = as each game made it);\n"
    "# the launcher's own sounds, 0 (off) .. 1.\n"
    "master_volume = 1\n"
    "even_loudness = 1\n"
    "sting_volume = 1\n"
    "\n"
    "# The launcher's own: how much the backgrounds and logos move: full, reduced or still;\n"
    "# 1 = leave out the games that can't be started here (not installed, program missing).\n"
    "motion = full\n"
    "hide_missing = 0\n";

constexpr const char* kSteamAppT4K = "688140";   // Tempest 4000 on Steam (store.steampowered.com/app/688140)
constexpr const char* kSteamAppSG = "27800";     // Space Giraffe on Steam (store.steampowered.com/app/27800)

enum class Kind { Program, Steam, NotYet, Promo };   // Promo: the MORE LLAMASOFT panel (A opens its list)

// The MORE LLAMASOFT list: Jeff's games on Steam (by year), then the free ones on GitHub: our other two collections
// and Frogacuda's OpenMinotaur (the Minotaur Project games natively on Windows, Android and ARM devices).
struct MoreGame {
  const char* key;     // its picture: art\more_<key>.png (tools/more_art.py)
  const char* title;
  const char* line;
  const char* app;     // Steam app ID, or nullptr (ours)
  const char* url;     // the store / project page
};
const MoreGame kMore[] = {
    {"gridrunner_revolution", "GRIDRUNNER REVOLUTION", "2010 - STEAM", "27810",
     "https://store.steampowered.com/app/27810/Gridrunner_Revolution/"},
    {"minotaur_arcade", "MINOTAUR ARCADE VOLUME 1", "2018 - STEAM - GRIDRUNNER AND GOATUP", "906110",
     "https://store.steampowered.com/app/906110/Minotaur_Arcade_Volume_1/"},
    {"polybius", "POLYBIUS", "2018 - STEAM", "906120", "https://store.steampowered.com/app/906120/POLYBIUS/"},
    {"moose_life", "MOOSE LIFE", "2020 - STEAM", "1342740", "https://store.steampowered.com/app/1342740/Moose_Life/"},
    {"akka_arrh", "AKKA ARRH", "2023 - STEAM", "2005680", "https://store.steampowered.com/app/2005680/Akka_Arrh/"},
    {"jeff_minter_story", "LLAMASOFT: THE JEFF MINTER STORY", "2024 - STEAM", "2236680",
     "https://store.steampowered.com/app/2236680/Llamasoft_The_Jeff_Minter_Story/"},
    {"i_robot", "I, ROBOT", "2025 - STEAM", "2932910", "https://store.steampowered.com/app/2932910/I_Robot/"},
    {"minotaur_project", "MINOTAUR PROJECT REMASTERED", "JEFF MINTER'S MINOTAUR PROJECT iOS GAMES ON PC", nullptr,
     "https://github.com/jedeyesniv-art/MinotaurProjectRemastered"},
    {"openminotaur", "OPENMINOTAUR - BY FROGACUDA", "MINOTAUR PROJECT iOS GAMES: WINDOWS, ANDROID, ARM", nullptr,
     "https://github.com/Frogacuda/OpenMinotaur"},
    {"llamasoft_st", "LLAMASOFT ON THE ST REMASTERED", "JEFF MINTER'S ATARI ST GAMES, REMASTERED", nullptr,
     "https://github.com/jedeyesniv-art/Llamatron-PC-Recomp"},
};
constexpr int kMoreFirstOurs = 7;

struct Game {
  const char* id;       // art and look (launcher_view): t81 t2k t3k sg txk t4k
  const char* title;
  const char* detail;   // year, platform
  const char* by;
  Kind kind;
  const char* target;   // program file name, or Steam app ID
  std::string status;   // why it can't start (empty = ready); for Steam games also "setup needed" (it still starts)
  std::vector<std::string> help;   // what to do, shown under the list while this entry is selected
  bool store = false;   // a Steam game not installed: A opens its Steam store page
  fs::path exe;         // a Steam game from elsewhere (OwnCopy): the launcher runs this program itself
  std::string variant;  // TxK: "PS VITA" / "PC BETA" when the PC beta is there (UP / DOWN change it)
  std::string page;     // a web page X opens (TxK's PC beta: Frogacuda's repo), with its hint
  std::string page_hint;
  std::wstring args;    // more on its command line (TEMPEST 2500: --t2500)
};

// TxK's 2015 PC beta is Frogacuda's: the January 2015 TxK VR demo opened up to the full game, made to run in 2D and
// in VR (OpenXR) by his TxKLauncher - his gift to the project. The launcher credits him and X opens his repo.
constexpr const char* kFrogacudaTxkRepo = "https://github.com/Frogacuda/TxK-VR-Demo-OpenXR-and-2D-Mod";

// The program a Steam game runs as (the launcher waits for it to hand it the front and to come back when it quits).
const wchar_t* SteamExe(const char* app) {
  if (std::strcmp(app, kSteamAppSG) == 0) return L"SpaceGiraffePC.exe";
  if (std::strcmp(app, kSteamAppT4K) == 0) return L"Tempest4000.exe";
  return nullptr;
}

// A running process by program name (opened for waiting on), or nullptr.
HANDLE FindProcess(const wchar_t* exe) {
  HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  if (snap == INVALID_HANDLE_VALUE) return nullptr;
  PROCESSENTRY32W pe{};
  pe.dwSize = sizeof(pe);
  HANDLE found = nullptr;
  for (BOOL ok = Process32FirstW(snap, &pe); ok && !found; ok = Process32NextW(snap, &pe))
    if (_wcsicmp(pe.szExeFile, exe) == 0)
      found = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID);
  CloseHandle(snap);
  return found;
}

// ---- Space Giraffe: the helper (src/sg/d3d9_proxy.cpp) next to the game, and its flavour setting ----

std::string ReadFile(const fs::path& p) {
  std::string s;
  if (FILE* f = _wfopen(p.c_str(), L"rb")) {
    char buf[4096];
    for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) s.append(buf, n);
    std::fclose(f);
  }
  return s;
}

// The value of the first "key" "value" pair after `from` in a Steam .vdf / .acf text.
std::string VdfValue(const std::string& s, const std::string& key, size_t from = 0) {
  const size_t k = s.find("\"" + key + "\"", from);
  if (k == std::string::npos) return "";
  const size_t a = s.find('"', k + key.size() + 2);
  if (a == std::string::npos) return "";
  std::string v;   // up to the closing quote; \" and \\ escaped (launch options: WINEDLLOVERRIDES=\"d3d9=n,b\")
  for (size_t i = a + 1; i < s.size(); ++i) {
    if (s[i] == '"') return v;
    if (s[i] == '\\' && i + 1 < s.size()) ++i;
    v += s[i];
  }
  return "";
}

// Running under Wine / Proton (the Steam Deck): ntdll has wine_get_version. LAUNCHER_FAKE_WINE=1: act so on Windows
// (tests).
bool UnderWine() {
  static const bool wine = GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") != nullptr ||
                           std::getenv("LAUNCHER_FAKE_WINE") != nullptr;
  return wine;
}

// Under Wine a helper DLL next to a program (xinput1_3.dll, d3d9.dll) is only used with a native-first override; a
// program we start inherits ours. Proton has a WINEDLLOVERRIDES of its own (its graphics DLLs among them): ours goes in
// front of it, not in its place. Put back as it was when this goes.
// (WINEDEBUG goes after Proton's own value instead: its "-all" would switch ours off.)
struct WineOverride {
  const wchar_t* var = L"WINEDLLOVERRIDES";
  std::wstring old;
  bool had = false, set = false;
  explicit WineOverride(const wchar_t* add, const wchar_t* name = L"WINEDLLOVERRIDES") : var(name) {
    if (!UnderWine()) return;
    const bool debug = std::wcscmp(var, L"WINEDEBUG") == 0;
    std::vector<wchar_t> b(32768);
    had = GetEnvironmentVariableW(var, b.data(), DWORD(b.size())) > 0;
    if (had) old = b.data();
    const std::wstring now = !had || old.empty() ? std::wstring(add)
                             : debug           ? old + L"," + add
                                               : std::wstring(add) + L";" + old;
    set = SetEnvironmentVariableW(var, now.c_str()) != 0;
    if (std::getenv("LAUNCHER_DRY_URL")) std::fprintf(stderr, "launcher: %ls=%ls\n", var, now.c_str());
  }
  ~WineOverride() {
    if (set) SetEnvironmentVariableW(var, had ? old.c_str() : nullptr);
  }
};

// Wine's per-program DLL setting in the prefix's registry (HKCU\Software\Wine\AppDefaults\<exe>\DllOverrides): read
// by Wine for that program however it was started. The environment way (WineOverride) did not reach the TxK PC beta's
// game on the Deck (owner, 2026-12-04: still no menu; our start log showed the variable set, the helper copied, and no
// helper log): Wine takes WINEDLLOVERRIDES from the Linux side of a process, which a change made here doesn't reach.
// Only under Wine; returns what it did, for the start log.
std::string WineAppOverride(const wchar_t* exe, const wchar_t* dll, const wchar_t* order) {
  if (!UnderWine()) return {};
  const std::wstring key = std::wstring(L"Software\\Wine\\AppDefaults\\") + exe + L"\\DllOverrides";
  HKEY k = nullptr;
  LONG r = RegCreateKeyExW(HKEY_CURRENT_USER, key.c_str(), 0, nullptr, 0, KEY_SET_VALUE, nullptr, &k, nullptr);
  if (r == ERROR_SUCCESS) {
    r = RegSetValueExW(k, dll, 0, REG_SZ, reinterpret_cast<const BYTE*>(order),
                       DWORD((std::wcslen(order) + 1) * sizeof(wchar_t)));
    RegCloseKey(k);
  }
  auto utf8 = [](const std::wstring& w) {   // (PathUtf8 comes later in this file)
    std::string o(WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, o.data(), int(o.size()), nullptr, nullptr);
    if (!o.empty()) o.pop_back();
    return o;
  };
  return "HKCU\\" + utf8(key) + " " + utf8(dll) + " = " + utf8(order) +
         (r == ERROR_SUCCESS ? ": ok\n" : ": error " + std::to_string(r) + "\n");
}

// Under Proton a Steam game runs in its own Wine prefix, out of our process list - but Linux's own list is on Wine's
// Z: drive: true while some process's command line (Z:\proc\<pid>\cmdline) names `exe`. LAUNCHER_PROC_DIR replaces
// Z:\proc (tests). False also when the list can't be read (then we never see the game).
bool LinuxProcessRunning(const wchar_t* exe) {
  const char* dir_env = std::getenv("LAUNCHER_PROC_DIR");
  const std::wstring dir = dir_env ? fs::path(dir_env).wstring() : L"Z:\\proc";
  std::string want;
  for (const wchar_t* c = exe; *c; ++c) want += char(std::tolower(char(*c)));
  WIN32_FIND_DATAW fd;
  HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
  if (h == INVALID_HANDLE_VALUE) return false;
  bool found = false;
  do {
    if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] < L'0' || fd.cFileName[0] > L'9') continue;
    if (FILE* f = _wfopen((dir + L"\\" + fd.cFileName + L"\\cmdline").c_str(), L"rb")) {
      char buf[4096];
      const size_t n = std::fread(buf, 1, sizeof buf, f);
      std::fclose(f);
      std::string s(buf, n);
      for (auto& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
      found = s.find(want) != std::string::npos;
    }
  } while (!found && FindNextFileW(h, &fd));
  FindClose(h);
  return found;
}

// A path as Steam wrote it, for this process: Linux paths ("/home/deck/...", "/run/media/...") are on Wine's Z:
// drive (LAUNCHER_LINUX_DRIVE overrides it, for tests on Windows); Windows paths stay.
fs::path HostPath(std::string p) {
  if (p.empty() || p[0] != '/') return fs::path(p);
  const char* drive = std::getenv("LAUNCHER_LINUX_DRIVE");
  for (auto& c : p) if (c == '/') c = '\\';
  return fs::path(std::string(drive ? drive : "Z:") + p);
}

// Steam's own folders: Windows Steam's (registry), and under Proton the real Steam client's, which Steam passes to
// every Proton game (a non-Steam shortcut too) as STEAM_COMPAT_CLIENT_INSTALL_PATH (a Linux path).
// LAUNCHER_NO_REGISTRY=1 skips the registry (tests of the Deck path on Windows).
std::vector<fs::path> SteamRoots() {
  std::vector<fs::path> roots;
  if (const char* p = std::getenv("STEAM_COMPAT_CLIENT_INSTALL_PATH"); p && *p) roots.push_back(HostPath(p));
  char steam[MAX_PATH] = {};
  DWORD size = sizeof(steam);
  if (!std::getenv("LAUNCHER_NO_REGISTRY") &&
      RegGetValueA(HKEY_CURRENT_USER, "Software\\Valve\\Steam", "SteamPath", RRF_RT_REG_SZ, nullptr, steam, &size) ==
          ERROR_SUCCESS)
    roots.push_back(fs::path(steam));
  return roots;
}

// The game's install folder (Steam's library folders, each with steamapps\appmanifest_<id>.acf); empty if not found.
// Also the installed check for the Steam entries (Windows and the Deck alike).
fs::path SteamGameDir(const char* app) {
  std::vector<fs::path> libs;
  for (const auto& root : SteamRoots()) {
    libs.push_back(root);
    const std::string vdf = ReadFile(root / "steamapps" / "libraryfolders.vdf");
    for (size_t at = 0; (at = vdf.find("\"path\"", at)) != std::string::npos; at += 6)
      libs.push_back(HostPath(VdfValue(vdf, "path", at)));
  }
  std::error_code ec;
  for (const auto& lib : libs) {
    const std::string acf = ReadFile(lib / "steamapps" / (std::string("appmanifest_") + app + ".acf"));
    const std::string dir = acf.empty() ? "" : VdfValue(acf, "installdir");
    if (!dir.empty() && fs::exists(lib / "steamapps" / "common" / dir, ec)) return lib / "steamapps" / "common" / dir;
  }
  return {};
}

// Windows Steam's program (registry SteamPath), or empty.
fs::path SteamExePath() {
  char steam[MAX_PATH] = {};
  DWORD size = sizeof(steam);
  if (RegGetValueA(HKEY_CURRENT_USER, "Software\\Valve\\Steam", "SteamPath", RRF_RT_REG_SZ, nullptr, steam, &size) !=
      ERROR_SUCCESS)
    return {};
  const fs::path exe = fs::path(steam) / "steam.exe";
  return fs::exists(exe) ? exe : fs::path{};
}

// Runs a program with arguments and does not wait; false on failure.
bool RunDetached(const fs::path& exe, const std::wstring& args) {
  STARTUPINFOW si{};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi{};
  std::wstring cmd = L"\"" + exe.wstring() + L"\" " + args;
  if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, exe.parent_path().c_str(), &si, &pi))
    return false;
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return true;
}

// Copies `src` to `dst` when missing or different; false on failure.
bool CopyIfDifferent(const fs::path& src, const fs::path& dst) {
  if (fs::exists(dst) && ReadFile(src) == ReadFile(dst)) return true;
  std::error_code ec;
  fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
  return !ec;
}

// Tempest 4000's program folders: Steam's install has Win10 and Win7-8 (each with Tempest4000.exe). A copy from
// elsewhere (`own` = its chosen / found program: Amazon, GOG) is laid out the same way when the program's folder is
// Win10 or Win7-8, else it is flat (just the program's folder).
std::vector<fs::path> T4KFolders(const fs::path& own) {
  fs::path root = own.empty() ? SteamGameDir(kSteamAppT4K) : own.parent_path();
  if (root.empty()) return {};
  if (!own.empty()) {
    const std::wstring name = root.filename().wstring();
    if (_wcsicmp(name.c_str(), L"Win10") != 0 && _wcsicmp(name.c_str(), L"Win7-8") != 0) return {root};
    root = root.parent_path();
  }
  std::vector<fs::path> out;
  std::error_code ec;
  for (const char* sub : {"Win10", "Win7-8"})
    if (fs::exists(root / sub, ec)) out.push_back(root / sub);
  return out;
}

// Tempest 4000's helper (src/t4k/xinput_proxy.cpp): xinput1_4.dll + xinput1_3.dll into its program folders, and its
// settings (spinner / mouse) into t4k_helper.txt beside each program (no file: the helper's defaults, as these).
std::string PrepareT4K(const fs::path& base, const fs::path& own = {}) {
  const std::vector<fs::path> dirs = T4KFolders(own);
  if (dirs.empty()) return "";
  for (const fs::path& from : {base / "Tempest 4000 helper", base / "t4k"}) {
    if (!fs::exists(from / "xinput1_4.dll")) continue;
    for (const fs::path& dir : dirs)
      for (const char* dll : {"xinput1_4.dll", "xinput1_3.dll"})
        if (fs::exists(from / dll) && !CopyIfDifferent(from / dll, dir / dll))
          return "could not copy the helper into Tempest 4000's folder";
    break;
  }
  char nums[200];
  std::snprintf(nums, sizeof(nums), "mouse = %.2f\nmouse_reverse = %d\nmouse_top_speed = %.0f\nskip_intro = %d\n",
                settings::Num("t4k_mouse", 1), settings::Num("t4k_mouse_reverse", 0) != 0 ? 1 : 0,
                settings::Num("t4k_mouse_speed", 0), settings::Num("t4k_skip_intro", 0) != 0 ? 1 : 0);
  std::string text = std::string("# Written by the Tempest Collection launcher.\n") + nums;
  for (const auto& [key, def] : {std::pair<const char*, const char*>{"mouse_left", "fire"}, {"mouse_right", "jump"},
                                 {"mouse_middle", "zap"}, {"mouse_x1", "none"}, {"mouse_x2", "none"}})
    text += std::string(key) + " = " + settings::Str(std::string("t4k_") + key, def) + "\n";
  const char* cfg = text.c_str();
  for (const fs::path& dir : dirs) {
    const fs::path file = dir / "t4k_helper.txt";
    if (ReadFile(file) == cfg) continue;
    FILE* f = _wfopen(file.c_str(), L"wb");
    if (!f) return "could not write t4k_helper.txt";
    std::fwrite(cfg, 1, std::strlen(cfg), f);
    std::fclose(f);
  }
  // Under Proton (the Deck): no music - the game plays Tracks_xwma when it is there, and Proton can't decode xWMA. The
  // Win7-8 build also has the music as ADPCM WAVs (Tracks_adpcm), used when Tracks_xwma is missing (ProtonDB, owner
  // 2026-11-17), so that folder is renamed out of the way (kept: a rename back restores it; a Steam "verify files"
  // brings it back and the next start renames it again). The Win10 build has only xWMA: the Deck needs the Win7-8 one
  // (Steam's "Tempest 4000" launch entry, or the launch option's Win10 -> Win7-8 swap).
  if (UnderWine()) {
    for (const fs::path& dir : dirs) {   // (only a build that has both: Win7-8, or a flat copy laid out like it)
      const fs::path snd = dir / "Assets" / "Sounds";
      std::error_code ec;
      if (fs::exists(snd / "Tracks_xwma", ec) && fs::exists(snd / "Tracks_adpcm", ec)) {
        fs::path off = snd / "Tracks_xwma.proton-off";
        if (fs::exists(off, ec)) fs::remove_all(off, ec);   // (a "verify files" restored the original: renamed again)
        fs::rename(snd / "Tracks_xwma", off, ec);
        if (ec) return "could not switch Tempest 4000 to its WAV music (" + ec.message() + ")";
      }
    }
  }
  return "";
}

// Puts the helper next to SpaceGiraffePC.exe (when missing or different) and the flavour into its sg_helper.txt
// (other lines kept). Returns an error message, or empty.
std::string PrepareSpaceGiraffe(const fs::path& base, const std::string& flavour, const fs::path& own = {}) {
  const fs::path dir = own.empty() ? SteamGameDir(kSteamAppSG) : own.parent_path();
  if (dir.empty()) return "";   // not found: Steam starts it as it is (a hand-installed helper still works)
  for (const fs::path& src : {base / "Space Giraffe helper" / "d3d9.dll", base / "sg" / "d3d9.dll"}) {
    if (!fs::exists(src)) continue;
    if (!CopyIfDifferent(src, dir / "d3d9.dll")) return "could not copy the helper into Space Giraffe's folder";
    break;
  }
  const fs::path cfg = dir / "sg_helper.txt";
  std::string text = ReadFile(cfg), out;
  bool done = false;
  for (size_t at = 0; at < text.size();) {
    size_t nl = text.find('\n', at);
    if (nl == std::string::npos) nl = text.size();
    std::string line = text.substr(at, nl - at);
    if (line.rfind("flavour", 0) == 0) { line = "flavour = " + flavour; done = true; }
    out += line + "\n";
    at = nl + 1;
  }
  if (!done) out += "flavour = " + flavour + "\n";
  if (FILE* f = _wfopen(cfg.c_str(), L"wb")) {
    std::fwrite(out.data(), 1, out.size(), f);
    std::fclose(f);
  } else {
    return "could not write sg_helper.txt";
  }
  return "";
}

// ---- copies from outside Steam (2026-11-27, a player's request: Tempest 4000 from Amazon) ----
// The launcher setting naming a Steam game's program when it comes from elsewhere ("" = none).
const char* OwnExeKey(const char* app) { return std::strcmp(app, kSteamAppSG) == 0 ? "sg_exe" : "t4k_exe"; }

fs::path Utf8Path(const std::string& s) { return fs::path(reinterpret_cast<const char8_t*>(s.c_str())); }
std::string PathUtf8(const fs::path& p) {
  const std::u8string u = p.u8string();
  return std::string(u.begin(), u.end());
}

// A copy found in the usual places of other stores (each drive's Amazon Games\Library, GOG Games, GOG Galaxy's
// Games), looked up once a session; empty if none. Tempest 4000 laid out like Steam's (Win10 + Win7-8): the Win7-8
// one under Wine (its music plays there), else Win10.
fs::path DetectOwnCopy(const char* app) {
  static std::map<std::string, fs::path> cache;
  if (auto it = cache.find(app); it != cache.end()) return it->second;
  const wchar_t* name = SteamExe(app);
  std::vector<fs::path> found;
  if (name && !std::getenv("LAUNCHER_NO_DETECT")) {
    const DWORD drives = GetLogicalDrives();
    for (int d = 2; d < 26; ++d) {   // C: .. Z: (not A: / B:)
      if (!(drives & (1u << d))) continue;
      const fs::path drive = std::wstring(1, wchar_t(L'A' + d)) + L":\\";
      if (GetDriveTypeW(drive.c_str()) != DRIVE_FIXED) continue;   // (no network / card / disc waits)
      for (const wchar_t* sub : {L"Amazon Games\\Library", L"GOG Games", L"Program Files (x86)\\GOG Galaxy\\Games",
                                 L"Program Files\\GOG Galaxy\\Games"}) {
        std::error_code ec;
        const fs::path root = drive / sub;
        if (!fs::is_directory(root, ec)) continue;
        for (auto it = fs::recursive_directory_iterator(root, fs::directory_options::skip_permission_denied, ec);
             !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
          if (it.depth() >= 3) it.disable_recursion_pending();
          if (_wcsicmp(it->path().filename().c_str(), name) == 0) found.push_back(it->path());
        }
      }
    }
  }
  fs::path pick;
  for (const fs::path& f : found) {
    const std::wstring folder = f.parent_path().filename().wstring();
    const bool preferred = _wcsicmp(folder.c_str(), UnderWine() ? L"Win7-8" : L"Win10") == 0;
    if (pick.empty() || preferred) pick = f;
  }
  return cache[app] = pick;
}

// The program a Steam game runs from when it comes from elsewhere: the one chosen in the settings menu (even if it
// is gone: `missing` then says so), else - only when Steam doesn't have it - one found by DetectOwnCopy.
fs::path OwnCopy(const char* app, bool steam_has_it, bool* missing) {
  *missing = false;
  const std::string chosen = settings::Str(OwnExeKey(app), "");
  if (!chosen.empty()) {
    std::error_code ec;
    if (fs::is_regular_file(Utf8Path(chosen), ec)) return Utf8Path(chosen);
    *missing = true;
    return Utf8Path(chosen);
  }
  return steam_has_it ? fs::path{} : DetectOwnCopy(app);
}

// The Steam launch options the player set for `app` (Steam's userdata\<id>\config\localconfig.vdf, apps\<app>\
// LaunchOptions), or nullopt-like "?" when Steam's settings can't be read. Read only: Steam keeps that file in memory
// while it runs and writes it back, so the launcher can't set the options - it tells the player instead.
std::string SteamLaunchOptions(const char* app) {
  bool any_config = false;
  for (const auto& root : SteamRoots()) {
    std::error_code ec;
    for (fs::directory_iterator it(root / "userdata", ec), end; !ec && it != end; it.increment(ec)) {
      const std::string s = ReadFile(it->path() / "config" / "localconfig.vdf");
      if (s.empty()) continue;
      any_config = true;
      const std::string key = std::string("\"") + app + "\"";
      for (size_t at = s.find(key); at != std::string::npos; at = s.find(key, at + 1)) {
        const size_t open = s.find_first_not_of(" \t\r\n", at + key.size());
        if (open == std::string::npos || s[open] != '{') continue;
        int depth = 0;
        size_t close = open;
        for (; close < s.size(); ++close) {
          if (s[close] == '{') ++depth;
          else if (s[close] == '}' && --depth == 0) break;
        }
        const std::string block = s.substr(open, close - open);
        if (block.find("\"LaunchOptions\"") != std::string::npos) return VdfValue(block, "LaunchOptions");
      }
    }
  }
  return any_config ? "" : "?";
}

struct SteamSetup {
  const char* app;
  const char* name;       // as Steam lists it
  const char* override;   // the launch option the helper needs under Proton
  const char* needle;     // what that option must contain
  const char* helper;     // the helper file in the launcher's folder
  const char* helper_dev; // ... or in build\ (development)
};
const SteamSetup kSetups[] = {
    // Tempest 4000: also the Win7-8 build - under Proton Steam picks "Play on Windows 10", whose music is xWMA only,
    // which Proton doesn't play (no music on the Deck); the Win7-8 build has the same tracks as ADPCM WAVs.
    {kSteamAppT4K, "Tempest 4000",
     "WINEDLLOVERRIDES=\"xinput1_3,xinput1_4=n,b\" bash -c 'exec \"${@/Win10/Win7-8}\"' -- %command%", "Win7-8",
     "Tempest 4000 helper\\xinput1_4.dll", "t4k\\xinput1_4.dll"},
    {kSteamAppSG, "Space Giraffe", "WINEDLLOVERRIDES=\"d3d9=n,b\" %command%", "d3d9", "Space Giraffe helper\\d3d9.dll",
     "sg\\d3d9.dll"},
};

std::string Lower(std::string s) {
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

// Tempest 3000's disc: the image (.iso, or a DVD .mdf / .img: the same sectors) and the .nuz beside it, in the first
// folder (as t3k.exe searches) that has either. `iso` is whichever uncompressed image it is.
struct T3kDisc { fs::path iso, nuz; };
T3kDisc FindT3kDisc(const fs::path& base) {
  for (const fs::path& d : {base, base / "game", base.parent_path().parent_path() / "Nuance_067"}) {
    std::error_code ec;
    fs::path iso, nuz;
    for (auto& e : fs::directory_iterator(d, ec)) {
      const std::string ext = Lower(e.path().extension().string());
      const std::string name = Lower(e.path().filename().string());
      if (name.find("tempest") == std::string::npos && name.find("t3k") == std::string::npos) continue;
      if (name.rfind("._", 0) == 0) continue;   // macOS metadata (AppleDouble) beside a copied file
      if ((ext == ".iso" || ext == ".mdf" || ext == ".img") && (iso.empty() || ext == ".iso")) iso = e.path();
      if (ext == ".nuz") nuz = e.path();
    }
    if (!iso.empty()) return {iso, fs::path(iso).replace_extension(".nuz")};
    if (!nuz.empty()) return {{}, nuz};
  }
  return {};
}

// The game files each program needs (searched as the program itself searches: next to it and in game\). Empty when
// they are there, else the launcher's help lines: what is missing and where it goes. The collection ships without
// them: the player brings their own.
// TxK's 2015 PC beta: the January 2015 TxK VR demo (TxK-DK2.exe, Llamasoft's Oculus DK2 build) in a folder named
// "TxK VR Demo", run by Frogacuda's TxKLauncher.exe in that folder (github.com/Frogacuda/TxK-VR-Demo-OpenXR-and-2D-Mod):
// it makes a patched copy (2D on the monitor, the full campaign, any frame rate) in its data folder and starts that.
fs::path FindTxkPc(const fs::path& base) {
  for (const fs::path& d : {base, base / "game", base.parent_path().parent_path()}) {
    std::error_code ec;
    if (fs::exists(d / "TxK VR Demo" / "TxK-DK2.exe", ec)) return d / "TxK VR Demo";
  }
  return {};
}
std::string TxkVersion() {   // vita, pc or vr
  const std::string v = settings::Str("txk_version", "vita");
  return v == "pc" || v == "vr" ? v : "vita";
}
bool TxkPcChosen() { return TxkVersion() != "vita"; }
// Tempest 2000: "native" (default since 2.0; t2k_native.exe: Frogacuda's native
// reconstruction, received 2026-12-08; offered when t2k_native.exe is beside the launcher) or "jaguar" (t2k.exe).
// TEMPEST 2500 ("t2500", 2026-12-09): t2k_native.exe --t2500 - Remaster with Jeff Minter's VLM-1 light synth in place
// of the stars (needs VirtualLightMachine.jag, mwenge's free build of the published VLM source, in game\).
std::string T2kVersion() {
  const std::string v = settings::Str("t2k_version", "native");
  return v == "native" || v == "t2500" ? v : "jaguar";
}
// A key = value from another program's settings file (the PC beta's own: userdata\txkpc_settings.txt, which its
// helper's menu writes), or def.
std::string FileSetting(const fs::path& file, const std::string& key, const std::string& def) {
  std::ifstream f(file);
  std::string line;
  auto trim = [](std::string t) {
    while (!t.empty() && std::isspace(static_cast<unsigned char>(t.back()))) t.pop_back();
    size_t i = 0;
    while (i < t.size() && std::isspace(static_cast<unsigned char>(t[i]))) ++i;
    return t.substr(i);
  };
  while (std::getline(f, line)) {
    if (const size_t h = line.find('#'); h != std::string::npos) line.resize(h);
    const size_t eq = line.find('=');
    if (eq != std::string::npos && trim(line.substr(0, eq)) == key) return trim(line.substr(eq + 1));
  }
  return def;
}
// Sets key = value in another program's settings file, keeping its other lines (a new file if there is none).
void SaveFileSetting(const fs::path& file, const std::string& key, const std::string& value) {
  std::vector<std::string> lines;
  {
    std::ifstream f(file);
    for (std::string line; std::getline(f, line);) {
      if (!line.empty() && line.back() == '\r') line.pop_back();
      lines.push_back(line);
    }
  }
  bool done = false;
  for (auto& line : lines) {
    std::string k = line.substr(0, std::min(line.find('='), line.find('#')));
    while (!k.empty() && std::isspace(static_cast<unsigned char>(k.back()))) k.pop_back();
    size_t i = 0;
    while (i < k.size() && std::isspace(static_cast<unsigned char>(k[i]))) ++i;
    if (line.find('=') != std::string::npos && k.substr(i) == key && !done) {
      line = key + " = " + value;
      done = true;
    }
  }
  if (!done) lines.push_back(key + " = " + value);
  std::ofstream o(file, std::ios::binary | std::ios::trunc);
  for (const auto& line : lines) o << line << "\n";
}
// Arcade Tempest's version: t81.exe's own setting (userdata\t81_settings.txt "version"; its menu has it too), chosen
// on the launcher's tile with UP / DOWN (owner, 2026-12-04): tempest = rev 3, temptube = Tempest Tubes.
fs::path T81Settings(const fs::path& base) { return base / "userdata" / "t81_settings.txt"; }
std::string T81Version(const fs::path& base) {
  return FileSetting(T81Settings(base), "version", "tempest") == "temptube" ? "temptube" : "tempest";
}

// An OpenXR runtime is set up (a VR headset's software: SteamVR, Meta Quest Link, WMR...): the loader's active runtime
// in the registry, or XR_RUNTIME_JSON. LAUNCHER_FAKE_OPENXR=1 pretends there is one (tests on a PC without VR).
// Under Proton the registry always names Proton's own wineopenxr (owner, 2026-12-04: PC BETA VR offered on the Deck,
// which has no headset); it only passes VR on to a Linux OpenXR runtime, so there one must be set up on the Linux side:
// the loader's active_runtime.json in the user's config ($XDG_CONFIG_HOME or ~/.config) or the system's (/etc/xdg),
// seen through Wine's Z: drive. LAUNCHER_FAKE_OPENXR_LINUX=<dir> (tests): that folder stands for the Linux home.
bool LinuxOpenXrRuntime() {
  std::vector<fs::path> homes;
  if (const char* t = std::getenv("LAUNCHER_FAKE_OPENXR_LINUX")) homes.push_back(t);
  if (const char* w = std::getenv("WINEHOMEDIR")) {   // "\\??\\Z:\\home\\deck"
    std::string h = w;
    if (h.rfind("\\??\\", 0) == 0) h = h.substr(4);
    homes.push_back(h);
  }
  if (const char* u = std::getenv("USER")) homes.push_back(fs::path("Z:\\home") / u);
  std::vector<fs::path> files;
  if (const char* x = std::getenv("XDG_CONFIG_HOME"); x && *x == '/') files.push_back(fs::path("Z:") / x / "openxr/1/active_runtime.json");
  for (const fs::path& h : homes) files.push_back(h / ".config" / "openxr" / "1" / "active_runtime.json");
  files.push_back("Z:\\etc\\xdg\\openxr\\1\\active_runtime.json");
  for (const fs::path& f : files) {
    std::error_code ec;
    if (fs::exists(f, ec)) return true;
  }
  return false;
}
bool OpenXrRuntime() {
  // (LAUNCHER_FAKE_OPENXR=reg: only the registry entry is pretended - Proton's - the rest is checked)
  const char* fake = std::getenv("LAUNCHER_FAKE_OPENXR");
  if ((fake && std::strcmp(fake, "reg") != 0) || std::getenv("XR_RUNTIME_JSON")) return true;
  wchar_t buf[1024] = {};
  DWORD size = sizeof(buf);
  const bool reg = fake || (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Khronos\\OpenXR\\1", L"ActiveRuntime",
                                         RRF_RT_REG_SZ, nullptr, buf, &size) == ERROR_SUCCESS && buf[0]);
  if (!reg) return false;
  return !UnderWine() || LinuxOpenXrRuntime();
}

std::vector<std::string> MissingGameFiles(const std::string& id, const fs::path& base, std::string* status) {
  const fs::path dirs[] = {base, base / "game", base.parent_path().parent_path()};
  auto any = [&](auto pred) {
    for (const fs::path& d : dirs) {
      std::error_code ec;
      for (auto& e : fs::directory_iterator(d, ec))
        if (pred(e)) return true;
    }
    return false;
  };
  if (id == "t81") {
    if (any([](const fs::directory_entry& e) { return Lower(e.path().filename().string()) == "tempest.zip"; })) return {};
    return {"Needs the MAME romset tempest.zip (MAME 0.289 or newer,",
            "merged or split) - put it in the game folder:", "    " + (base / "game").string()};
  }
  if (id == "t2k") {
    if (any([](const fs::directory_entry& e) {
          const std::string ext = Lower(e.path().extension().string());
          const std::string name = Lower(e.path().filename().string());
          return (ext == ".jag" || ext == ".j64" || ext == ".rom") && name.rfind("._", 0) != 0 &&
                 name.find("tempest") != std::string::npos;
        }))
      return {};
    return {"Needs the Tempest 2000 cartridge image (.jag or .j64,",
            "the name containing \"Tempest\") in the game folder:", "    " + (base / "game").string()};
  }
  if (id == "t3k") {
    if (!FindT3kDisc(base).iso.empty() || !FindT3kDisc(base).nuz.empty()) return {};
    return {"Needs the Tempest 3000 disc image (.iso or .mdf, the name", "containing \"Tempest\") in the game folder:",
            "    " + (base / "game").string(), "(on its first start the launcher offers to compress it: 743 -> 196 MB)"};
  }
  if (id == "txk") {
    auto is_game = [](const fs::directory_entry& e) {
      return e.is_directory() && e.path().filename().string().rfind("PCS", 0) == 0 &&
             fs::exists(e.path() / "eboot.bin") && fs::exists(e.path() / "sce_sys" / "param.sfo");
    };
    // A Vitamin dump (the old dumper adds its loader sce_module\steroid.suprx): Vita3K refuses that module ("You're
    // trying to load a vitamin dump") and the game crashes at once. Only flagged when no other game folder is there.
    auto vitamin = [](const fs::directory_entry& e) { return fs::exists(e.path() / "sce_module" / "steroid.suprx"); };
    bool game = any([&](const fs::directory_entry& e) { return is_game(e) && !vitamin(e); });
    if (!game) {   // TxK's PSN package (any region; vita_pkg.h): fine with its licence beside it (or installed)
      vitapkg::Info info;
      const fs::path pkg = vitapkg::FindTxK({std::begin(dirs), std::end(dirs)}, &info);
      if (!pkg.empty()) {
        if (!vitapkg::FindLicence(pkg, info, base / "system" / "vita3k").empty()) {
          game = true;
        } else {
          const std::string stem = pkg.stem().string();
          if (status) *status = "licence needed";
          return {"TxK's package (" + info.title_id + ") needs its licence: the zRIF text in a file named",
                  "    " + (stem.size() > 40 ? stem.substr(0, 40) + "..." : stem) + ".zrif",
                  "(any name is fine if it is the only .zrif there), or its work.bin / .rif licence,",
                  "next to the package in " + pkg.parent_path().string()};
        }
      }
    }
    if (!game && any([&](const fs::directory_entry& e) { return is_game(e) && vitamin(e); })) {
      if (status) *status = "unsupported game dump";
      return {"A Vitamin dump (sce_module\\steroid.suprx): Vita3K can't run it.",
              "Make a NoNpDrm / FAGDec dump (or use the .pkg + zRIF key)",
              "and put its folder (e.g. PCSB00494) in the game folder:", "    " + (base / "game").string()};
    }
    const bool firmware = fs::exists(base / "system" / "vita3k" / "vs0") ||
                          fs::exists(base / "vita_firmware" / "PSVUPDAT.PUP");
    std::vector<std::string> help;
    if (!game) help.push_back("Needs the TxK game folder (e.g. PCSB00494, with eboot.bin) or its .pkg in game\\");
    if (!firmware) {
      help.push_back(std::string(game ? "Needs" : "and") + " the Vita firmware PSVUPDAT.PUP + font PSP2UPDAT.PUP");
      help.push_back("(both free from Sony's site) in vita_firmware\\");
    }
    if (!help.empty()) help.push_back("    in " + base.string());
    return help;
  }
  return {};
}

std::vector<Game> MakeGames(const fs::path& base) {
  std::vector<Game> g = {
      {"t81", "TEMPEST", "1981 - ARCADE", "ATARI - DAVE THEURER", Kind::Program, "t81.exe", ""},
      {"t2k", "TEMPEST 2000", "1994 - ATARI JAGUAR", "LLAMASOFT", Kind::Program, "t2k.exe", ""},
      {"t3k", "TEMPEST 3000", "2000 - NUON", "LLAMASOFT", Kind::Program, "t3k.exe", ""},
      {"sg", "SPACE GIRAFFE", "2008 - PC - STEAM", "LLAMASOFT", Kind::Steam, kSteamAppSG, ""},
      {"txk", "TxK", "2014 - PS VITA", "LLAMASOFT", Kind::Program, "txk.exe", ""},
      {"t4k", "TEMPEST 4000", "2018 - PC - STEAM", "LLAMASOFT", Kind::Steam, kSteamAppT4K, ""},
      {"more", "MORE LLAMASOFT", "JEFF MINTER'S GAMES ON STEAM", "AND OUR OTHER REMASTERED COLLECTIONS", Kind::Promo, "",
       ""},
  };
  const bool txk_pc_there = !FindTxkPc(base).empty();
  for (auto& x : g) {
    if (std::strcmp(x.id, "t2k") == 0 && fs::exists(base / "t2k_native.exe")) {   // (without it: the Jaguar version)
      const std::string v = T2kVersion();
      x.variant = v == "t2500" ? "TEMPEST 2500" : v == "native" ? "NATIVE" : "JAGUAR";
      if (v != "jaguar") {
        x.detail = "1994 - ATARI JAGUAR - NATIVE";
        x.by = "LLAMASOFT - NATIVE PORT BY FROGACUDA AND JEDEYESNIV";
        x.target = "t2k_native.exe";
      }
      if (v == "t2500") {
        x.title = "TEMPEST 2500, OR SPACE HORSE";   // (owner 2026-12-12)
        x.detail = "NATIVE T2K + VLM-1 LIGHT SYNTH";
        x.args = L" --t2500";
        if (!fs::exists(base / "game" / "VirtualLightMachine.jag")) {
          x.status = "game files needed";
          x.help = {"Download VirtualLightMachine.jag from mwenge (free, built from the published",
                    "VLM source): github.com/mwenge/vlm/releases - and put it in the game folder:",
                    "    " + (base / "game").string(), "(or UP / DOWN: Tempest 2000 without the light synth)"};
        }
      }
    }
    if (std::strcmp(x.id, "t81") == 0 && T81Version(base) == "temptube") {
      x.variant = "TEMPEST TUBES";
      x.detail = "1981 - ARCADE - TEMPEST TUBES";
    } else if (std::strcmp(x.id, "t81") == 0) {
      x.variant = "REV 3";
    }
    if (std::strcmp(x.id, "txk") == 0 && (txk_pc_there || TxkPcChosen())) {
      const std::string v = TxkVersion();
      x.variant = v == "vr" ? "PC BETA VR" : v == "pc" ? "PC BETA" : "PS VITA";
      if (TxkPcChosen()) {
        x.detail = v == "vr" ? "2015 - PC BETA - VR" : "2015 - PC BETA";
        x.by = "LLAMASOFT - 2D / VR MOD BY FROGACUDA";
        x.page = kFrogacudaTxkRepo;
        x.page_hint = "X  FROGACUDA'S PAGE";
        x.target = "TxKLauncher.exe";
        const fs::path dir = FindTxkPc(base);
        if (dir.empty()) {
          x.status = "game files needed";
          x.help = {"Needs the January 2015 TxK VR demo (TxK-DK2.exe) in a folder named \"TxK VR Demo\"",
                    "in the game folder:", "    " + (base / "game").string(), "(or UP / DOWN: the PS Vita version)"};
        } else if (!fs::exists(dir / "TxKLauncher.exe")) {
          x.status = "TxKLauncher.exe not found";
          x.help = {"Needs Frogacuda's TxKLauncher.exe (github.com/Frogacuda/", "TxK-VR-Demo-OpenXR-and-2D-Mod) in",
                    "    " + PathUtf8(dir)};
        } else if (v == "vr" && !OpenXrRuntime()) {
          x.status = "no VR runtime";
          x.help = {"VR needs a headset and its OpenXR runtime set up (SteamVR, Meta Quest",
                    "Link, Windows Mixed Reality ...; the headset's app makes it the active one).",
                    "(or UP / DOWN: PC BETA on the monitor)"};
        }
        continue;
      }
    }
    if (x.kind == Kind::NotYet) x.status = "coming later";
    else if (x.kind == Kind::Program && !fs::exists(base / x.target)) x.status = std::string(x.target) + " not found";
    else if (x.kind == Kind::Program) {
      std::string status = "game files needed";
      // (keeps help set above, e.g. TEMPEST 2500's VirtualLightMachine.jag, when the game's own files are all there)
      if (auto help = MissingGameFiles(x.id, base, &status); !help.empty()) { x.help = help; x.status = status; }
    }
    else if (x.kind == Kind::Steam) {
      const SteamSetup* su = nullptr;
      for (const auto& s : kSetups)
        if (std::strcmp(s.app, x.target) == 0) su = &s;
      const bool steam = !SteamGameDir(x.target).empty();
      bool gone = false;
      const fs::path own = OwnCopy(x.target, steam, &gone);
      if (gone) {
        x.status = "program not found";
        x.help = {"The program chosen for it is gone:", "    " + PathUtf8(own),
                  "Choose it again (or use Steam again) in the settings: Back."};
      } else if (!own.empty()) {
        x.exe = own;
        x.detail = std::strcmp(x.target, kSteamAppSG) == 0 ? "2008 - PC" : "2018 - PC";
        if (!fs::exists(base / su->helper) && !fs::exists(base / su->helper_dev)) {
          x.status = "helper missing";
          x.help = {std::string("The helper is missing from the launcher's folder: ") + su->helper,
                    "(copy it back from the Tempest Collection package)"};
        }
      } else if (!steam) {
        x.status = "not installed";
        x.store = true;
        x.help = {std::string("Buy and install ") + su->name + " in Steam (A opens its store page).",
                  "Then come back here: the launcher sets it up each time it starts it.",
                  "Have it from elsewhere (Amazon, GOG)? Back > settings > choose its program."};
      } else if (!fs::exists(base / su->helper) && !fs::exists(base / su->helper_dev)) {
        x.status = "helper missing";
        x.help = {std::string("The helper is missing from the launcher's folder: ") + su->helper,
                  "(copy it back from the Tempest Collection package)"};
      } else if (UnderWine()) {
        const std::string opts = SteamLaunchOptions(x.target);
        if (opts != "?" && opts.find(su->needle) == std::string::npos) {
          x.status = "setup needed";
          x.help = {"One-time setup on the Steam Deck - in Steam:",
                    std::string(su->name) + " > Properties > General > Launch Options:",
                    std::string("    ") + su->override,
                    "(A starts it anyway, without the helper)"};
        }
      }
    }
  }
  return g;
}

// A process's visible top-level window, if it has one yet.
HWND FindProcessWindow(DWORD pid) {
  struct Want { DWORD pid; HWND hwnd; } want{pid, nullptr};
  EnumWindows(
      [](HWND h, LPARAM p) -> BOOL {
        auto* w = reinterpret_cast<Want*>(p);
        DWORD owner = 0;
        GetWindowThreadProcessId(h, &owner);
        if (owner == w->pid && IsWindowVisible(h) && !GetWindow(h, GW_OWNER)) {
          w->hwnd = h;
          return FALSE;
        }
        return TRUE;
      },
      reinterpret_cast<LPARAM>(&want));
  return want.hwnd;
}

// Brings our window to the front even when Windows' foreground lock refuses a plain SetForegroundWindow (after a
// Steam game exits, Steam's own window has the front, so the pad drives Steam - its UI sounds - not us). Joins the
// foreground window's input queue for the call; if that is still refused, a synthetic Alt tap makes us the
// process that received the last input, which the lock allows. Returns true when we have the front.
bool ForceForeground(HWND me) {
  if (!me) return false;
  if (GetForegroundWindow() == me) return true;
  if (IsIconic(me)) ShowWindow(me, SW_RESTORE);
  const HWND fg = GetForegroundWindow();
  const DWORD fg_thread = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
  const DWORD my_thread = GetCurrentThreadId();
  const bool attached = fg_thread && fg_thread != my_thread && AttachThreadInput(my_thread, fg_thread, TRUE);
  BringWindowToTop(me);
  SetForegroundWindow(me);
  SetActiveWindow(me);
  SetFocus(me);
  if (attached) AttachThreadInput(my_thread, fg_thread, FALSE);
  if (GetForegroundWindow() != me) {
    INPUT in[2]{};
    in[0].type = in[1].type = INPUT_KEYBOARD;
    in[0].ki.wVk = in[1].ki.wVk = VK_MENU;
    in[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, in, sizeof(INPUT));
    SetForegroundWindow(me);
  }
  return GetForegroundWindow() == me;
}

// Starts a game program next to the launcher; returns its process handle (nullptr on failure).
HANDLE StartProgram(const fs::path& exe, const std::wstring& args = L"") {
  AllowSetForegroundWindow(ASFW_ANY);   // we have the foreground, so the game may take it
  STARTUPINFOW si{};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi{};
  std::wstring cmd = L"\"" + exe.wstring() + L"\" --from-launcher" + args;   // (the game's menu then says "Return to launcher")
  if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) return nullptr;
  CloseHandle(pi.hThread);
  return pi.hProcess;
}

// The view's entries for the games (their status and setup help with them).
std::vector<lview::Entry> ViewEntries(const std::vector<Game>& games) {
  std::vector<lview::Entry> out;
  for (const Game& g : games) {
    lview::Entry e;
    e.id = g.id;
    e.title = g.title;
    e.line1 = g.detail;
    e.line2 = g.by;
    e.status = g.status;
    e.help = g.help;
    e.ready = g.status.empty() || g.status == "setup needed" || g.store;
    if (g.kind == Kind::Promo) e.action = "SEE THE LIST";
    if (std::strcmp(g.target, kSteamAppSG) == 0 && (g.status.empty() || g.status == "setup needed"))
      e.variant = settings::Str("sg_flavour", "acid") == "acid" ? "ACID" : "NUXX";
    if (!g.variant.empty()) e.variant = g.variant;
    if (std::strcmp(g.id, "txk") == 0 && g.variant.rfind("PC BETA", 0) == 0) e.art = "txk_pc";   // (purple, "PC BETA")
    // TEMPEST 2500: the T2K cover in lurid neon with its own logo (tools/t2500_art.py; owner 2026-12-12)
    if (std::strcmp(g.id, "t2k") == 0 && g.variant == "TEMPEST 2500") e.art = "t2500";
    if (!g.page.empty()) e.link_hint = g.page_hint;
    out.push_back(e);
  }
  return out;
}

// Can't be started here at all (left out with hide_missing): not installed, not made yet, its program missing. A Steam
// game that is installed but not set up stays (it still starts).
bool Missing(const Game& g) {
  return g.store || g.kind == Kind::NotYet || (g.kind == Kind::Program && !g.status.empty());
}

// Steam Input's pad (a Steam Controller through the launcher's Steam shortcut) is a virtual XInput pad inside this
// process: while a Steam game started by us runs (Tempest 4000, Space Giraffe) Steam takes it away, and it gives it back
// without a Windows device-change notice - the only thing SDL re-scans on (its XInput poll runs only when notices fail
// altogether). Owner, 2026-12-12: back from Tempest 4000 the launcher took only the keyboard. So XInput's 4 slots are
// checked once a second (through Steam's hook, as SDL would), and a slot that comes back restarts SDL's gamepads.
void RedetectReturnedPads() {
  using CapsFn = DWORD(WINAPI*)(DWORD, DWORD, void*);
  static CapsFn caps = [] {
    HMODULE x = LoadLibraryW(L"xinput1_4.dll");
    if (!x) x = LoadLibraryW(L"xinput1_3.dll");
    return x ? reinterpret_cast<CapsFn>(GetProcAddress(x, "XInputGetCapabilities")) : nullptr;
  }();
  static unsigned had = ~0u;   // (~0 = not read yet)
  static uint64_t last = 0;
  const uint64_t now = SDL_GetTicksNS();
  if (!caps || now - last < 1000000000ull) return;
  last = now;
  unsigned mask = 0;
  for (DWORD user = 0; user < 4; ++user) {
    BYTE c[64] = {};   // (XINPUT_CAPABILITIES: 20 bytes)
    if (caps(user, 1 /* XINPUT_FLAG_GAMEPAD */, c) == ERROR_SUCCESS) mask |= 1u << user;
  }
  const bool back = had != ~0u && (mask & ~had) != 0;
  had = mask;
  if (!back) return;
  std::fprintf(stderr, "launcher: XInput pad back (slots %x): gamepads opened again\n", mask);
  SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
  SDL_InitSubSystem(SDL_INIT_GAMEPAD);
  int n = 0;
  if (SDL_JoystickID* ids = SDL_GetGamepads(&n)) {
    for (int k = 0; k < n; ++k)
      if (!SDL_GetGamepadFromID(ids[k])) SDL_OpenGamepad(ids[k]);
    SDL_free(ids);
  }
}

// The first open pad (the settings menu reads its held buttons).
SDL_Gamepad* FirstPad() {
  int n = 0;
  SDL_JoystickID* ids = SDL_GetGamepads(&n);
  SDL_Gamepad* pad = nullptr;
  for (int k = 0; k < n && !pad; ++k) pad = SDL_GetGamepadFromID(ids[k]);
  SDL_free(ids);
  return pad;
}

// The launcher menu's own actions (menu::Update returns them).
enum LauncherAction : int { kCompressDisc = menu::kGameAction, kDeleteIso, kAskDiscAgain, kPickSG, kPickT4K,
                            kSteamSG, kSteamT4K };

// The file dialog's answer (SDL calls back on its own thread): the chosen program, read by the main loop.
struct ExePick {
  std::mutex lock;
  std::string app, path;   // app = whose program (Steam app ID); path = "" when cancelled
  bool done = false;
};
ExePick g_pick;
void SDLCALL OnExePicked(void*, const char* const* files, int) {
  std::lock_guard<std::mutex> hold(g_pick.lock);
  g_pick.path = files && files[0] ? files[0] : "";
  g_pick.done = true;
}

}  // namespace

int main(int argc, char** argv) {
  std::string shot;   // --shot=<file.bmp>: draw one frame, save it, exit (tests)
  int select_arg = -1;   // --select=N: start with entry N selected (tests: its instructions in --shot)
  bool steam_button_arg = false;   // --steam-button: press Y (add to Steam / its art) at start (tests)
  bool press_down = false;
  bool press_start = false;        // --press-start: press A on the selected entry at start (tests: its questions)
  std::string compress_test;       // --compress-test=<iso>
  // Tests of the T3K disc questions (with --press-start): --answers=<y|n per question, in order; c = cancel the
  // compression>, and
  // --prompt-shots=<prefix> saves <prefix>N.bmp of each question (and the progress every 5 s); exits at the start warp.
  std::string answers_arg, prompt_shots;
  int menu_test = 0;
  int more_test = -1;
  std::string menu_action;
  int autostart = -1;   // --autostart=N: start game N (list order) at once (tests; logs the focus hand-over)
  for (int i = 1; i < argc; ++i) {
    if (std::string(argv[i]).rfind("--shot=", 0) == 0) shot = argv[i] + 7;
    if (std::string(argv[i]).rfind("--autostart=", 0) == 0) autostart = std::atoi(argv[i] + 12);
    if (std::string(argv[i]).rfind("--select=", 0) == 0) select_arg = std::atoi(argv[i] + 9);
    if (std::string(argv[i]) == "--steam-button") steam_button_arg = true;
    if (std::string(argv[i]) == "--press-start") press_start = true;
    if (std::string(argv[i]) == "--press-down") press_down = true;   // (tests: UP / DOWN once on the selected entry)
    if (std::string(argv[i]).rfind("--compress-test=", 0) == 0) compress_test = argv[i] + 16;
    if (std::string(argv[i]).rfind("--answers=", 0) == 0) answers_arg = argv[i] + 10;
    if (std::string(argv[i]).rfind("--prompt-shots=", 0) == 0) prompt_shots = argv[i] + 15;
    if (std::string(argv[i]) == "--menu") menu_test = 1;       // the settings menu open at start (tests)
    if (std::string(argv[i]) == "--menu=all") menu_test = 2;   // ... with every section open
    if (std::string(argv[i]).rfind("--more=", 0) == 0) more_test = std::atoi(argv[i] + 7);   // the list open, row N
    // --menu-action=compress|delete: the settings menu's T3K disc item chosen at start (tests, with --answers /
    // --prompt-shots as --press-start)
    if (std::string(argv[i]).rfind("--menu-action=", 0) == 0) menu_action = argv[i] + 14;
  }
  // --compress-test=<iso>: compress it to <iso>.nuz without the window (tests), print the result, exit
  if (!compress_test.empty()) {
    const fs::path iso(compress_test);
    t3kc::Job job;
    const uint64_t t0 = SDL_GetTicks();
    t3kc::Start(&job, iso, fs::path(iso).replace_extension(".nuz"),
                fs::path(SDL_GetBasePath()) / "libsndfile_x64.dll");
    while (job.phase != 3) SDL_Delay(100);
    job.worker.join();
    std::fprintf(stderr, "compress test: %s in %.1f s %s\n", job.ok ? "ok" : "FAILED", (SDL_GetTicks() - t0) / 1000.0,
                 job.error.c_str());
    return job.ok ? 0 : 1;
  }
  SetProcessDPIAware();
  // The Deck: the pad must reach the launcher after a Steam game even before it has input focus (see bg_ok).
  if (UnderWine()) SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
    std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
    return 1;
  }
  const fs::path base(SDL_GetBasePath());
  const fs::path udir = base / "userdata";
  fs::create_directories(udir);
  settings::SetDefaultText(kDefaults);
  settings::Load((udir / "launcher_settings.txt").string());

  SDL_Window* win = SDL_CreateWindow("Tempest Collection", 1280, 720, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
  SDL_Renderer* ren = win ? SDL_CreateRenderer(win, nullptr) : nullptr;
  if (!ren) {
    std::fprintf(stderr, "window: %s\n", SDL_GetError());
    return 1;
  }
  SDL_SetRenderVSync(ren, 1);
  SDL_HideCursor();   // pad / keyboard only
  if (settings::Num("fullscreen", 1) != 0) SDL_SetWindowFullscreen(win, true);

  // the art: art\ next to the program (the play folder), else the repo's art\panels (build\tempest.exe)
  const fs::path art = fs::exists(base / "art") ? base / "art" : base / ".." / "art" / "panels";
  lview::Init(ren, art);
  std::vector<Game> games;
  int sel = 0;
  // The list (again after a game, or when hide_missing changes): the selection stays on the same game if it is there.
  auto reload_games = [&] {
    const std::string was = sel < int(games.size()) ? games[sel].id : "t2k";   // (at start: Tempest 2000)
    std::vector<Game> all = MakeGames(base), shown;
    if (settings::Num("hide_missing", 0) != 0)
      for (Game& g : all)
        if (!Missing(g)) shown.push_back(g);
    games = shown.empty() ? all : shown;   // (never an empty list)
    sel = 0;
    for (int k = 0; k < int(games.size()); ++k)
      if (was == games[k].id) sel = k;
    lview::SetEntries(ViewEntries(games));
  };
  reload_games();
  // the stings: each game's lane click on selecting it, its death on starting it (sounds\ or the repo's art\sounds)
  {
    const fs::path snd = fs::exists(base / "sounds") ? base / "sounds" : base / ".." / "art" / "sounds";
    std::vector<std::string> ids;
    for (const Game& g : MakeGames(base)) ids.push_back(g.id);   // (every game: hidden ones may come back)
    const int n = lsound::Init(snd, ids);
    if (!shot.empty()) std::fprintf(stderr, "launcher: %d sound stings from %s\n", n, snd.string().c_str());
  }
  if (select_arg >= 0 && select_arg < int(games.size())) sel = select_arg;
  std::string message;
  HANDLE child = nullptr;
  uint64_t child_started = 0, child_first_push = 0;
  int child_pushed = 0;        // times the game's window was brought to the front
  std::string starting;        // "Starting TxK..." shown underneath while the game loads
  const wchar_t* child_window_exe = nullptr;   // the game's window belongs to this program, not `child` (TxK PC beta)
  // TxK PC beta in VR: his probe asks the runtime for a linear colour swap chain by default; SteamVR with a PSVR2 offers
  // only sRGB ones (a player, 2026-12-06: "Probe stopped: The runtime does not support the selected TxK projection
  // color format"; his TXK_OPENXR_SRGB=1 fixed it, colours good). When a VR start ends with that line in this start's
  // openxr.log, start again at once with TXK_OPENXR_SRGB=1 and remember it (userdata\txk_pc_vr.txt color=srgb).
  int txk_vr_i = -1;            // the game index of a VR start that may be retried
  fs::file_time_type txk_vr_log_before{};
  uint64_t ignore_until = 0;   // input that arrives just after a game quits is not for us
  const wchar_t* steam_wait = nullptr;   // a Steam game's program we wait to appear (then it is `child`)
  uint64_t steam_wait_start = 0, last_push = 0;
  // Under Proton (the Deck): a started Steam game is watched in Linux's process list; when it ends the launcher takes
  // the front and the pad back by itself (gamescope shows it again, but without input focus it needed a screen tap).
  // The pad works without focus there (SDL background events) only when bg_ok: at start, and after a watched game
  // ended - never while a game may be running.
  const wchar_t* deck_exe = nullptr;
  uint64_t deck_start = 0, deck_check = 0;
  bool deck_seen = false, bg_ok = true;
  int deck_misses = 0;
  float stick_y = 0.f;
  bool running = true;
  uint64_t last_frame = 0;
  int frames = 0;

  // The screen under a starting game: its logo and "STARTING <title>..." on black.
  int starting_i = -1;
  auto draw_starting = [&] {
    lview::DrawStarting(ren, starting_i, starting);
    SDL_RenderPresent(ren);
  };
  auto start = [&](int i) {
    const Game& g = games[i];
    starting_i = i;
    message.clear();
    child_window_exe = nullptr;
    if (g.store) {   // not installed: its Steam store page
      const std::string url = std::string("steam://store/") + g.target;
      message = SDL_OpenURL(url.c_str()) ? "opening the Steam store page..." : "could not open Steam";
      return;
    }
    if (!g.status.empty() && g.status != "setup needed") {   // (setup needed: it starts without the helper)
      message = std::string(g.title) + ": " + g.status;
      return;
    }
    if (g.kind == Kind::Steam && !g.exe.empty()) {   // from elsewhere: the helper next to it, then run it ourselves
      const bool sg = std::strcmp(g.target, kSteamAppSG) == 0;
      const std::string err = sg ? PrepareSpaceGiraffe(base, settings::Str("sg_flavour", "acid"), g.exe)
                                 : PrepareT4K(base, g.exe);
      if (!err.empty()) {
        message = err;
        return;
      }
      fs::path exe = g.exe;
      std::error_code ec;
      if (!sg && UnderWine() && _wcsicmp(exe.parent_path().filename().c_str(), L"Win10") == 0 &&
          fs::exists(exe.parent_path().parent_path() / "Win7-8" / exe.filename(), ec))
        exe = exe.parent_path().parent_path() / "Win7-8" / exe.filename();   // (its music plays under Proton)
      // Under Wine the helper DLL next to it is used only with a native-first setting: Wine's registry entry for this
      // program (the environment way never reached a game on the Deck, see WineAppOverride).
      std::string wine_log;
      for (const wchar_t* dll : sg ? std::vector<const wchar_t*>{L"d3d9"}
                                   : std::vector<const wchar_t*>{L"xinput1_3", L"xinput1_4"})
        wine_log += WineAppOverride(exe.filename().c_str(), dll, L"native,builtin");
      if (std::getenv("LAUNCHER_DRY_URL")) {   // tests: don't really start it
        std::fprintf(stderr, "%slauncher: would run %s\n", wine_log.c_str(), PathUtf8(exe).c_str());
        return;
      }
      starting = std::string("STARTING ") + g.title + "...";
      draw_starting();
      WineOverride wine(sg ? L"d3d9=n,b" : L"xinput1_3,xinput1_4=n,b");   // (as well; harmless)
      AllowSetForegroundWindow(ASFW_ANY);
      STARTUPINFOW si{};
      si.cb = sizeof(si);
      PROCESS_INFORMATION pi{};
      std::wstring cmd = L"\"" + exe.wstring() + L"\"";
      const std::wstring dir = exe.parent_path().wstring();
      const bool ok = CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, dir.c_str(), &si, &pi);
      if (!ok) {
        starting.clear();
        message = std::string("could not start ") + PathUtf8(exe.filename());
        return;
      }
      CloseHandle(pi.hThread);
      child = pi.hProcess;
      child_started = SDL_GetTicksNS();
      child_pushed = 0;
      return;
    }
    if (g.kind == Kind::Steam) {
      const std::string err = std::strcmp(g.target, kSteamAppSG) == 0
                                  ? PrepareSpaceGiraffe(base, settings::Str("sg_flavour", "acid"))
                                  : PrepareT4K(base);
      if (!err.empty()) {
        message = err;
        return;
      }
      // We have the front now: let the game (started by Steam, not by us) take it when its window appears.
      AllowSetForegroundWindow(ASFW_ANY);
      const std::string url = std::string("steam://rungameid/") + g.target;
      if (std::getenv("LAUNCHER_DRY_URL")) {   // tests: don't really start it
        std::fprintf(stderr, "launcher: would open %s\n", url.c_str());
      } else if (!SDL_OpenURL(url.c_str())) {
        message = "could not open Steam";
        return;
      }
      // Wait for its program underneath, as for our own games - not under Proton: there each Steam game runs in its own
      // Wine prefix, out of our sight (and the Deck's gamescope puts the new game in front itself).
      if (const wchar_t* exe = UnderWine() ? nullptr : SteamExe(g.target)) {
        starting = std::string("STARTING ") + g.title + "...";
        draw_starting();
        steam_wait = exe;
        steam_wait_start = SDL_GetTicksNS();
      } else {
        message = std::string("starting ") + g.title + " in Steam...";
        if (UnderWine() && SteamExe(g.target)) {   // watch Linux's process list for it (see LinuxProcessRunning)
          deck_exe = SteamExe(g.target);
          deck_start = SDL_GetTicksNS();
          deck_seen = false;
          deck_misses = 0;
          bg_ok = false;   // the pad is the game's now
        }
      }
      return;
    }
    if (std::strcmp(g.id, "txk") == 0 && TxkPcChosen()) {   // the 2015 PC beta: Frogacuda's launcher (monitor / VR)
      const bool vr = TxkVersion() == "vr";
      const fs::path dir = FindTxkPc(base), exe = dir / "TxKLauncher.exe";
      const fs::path vr_file = udir / "txk_pc_vr.txt", xr_log = udir / "txk_pc" / "openxr.log";
      const bool srgb = vr && FileSetting(vr_file, "color", "auto") == "srgb";
      // (inherited by his launcher and its probe; set only for VR with sRGB, else taken away)
      SetEnvironmentVariableW(L"TXK_OPENXR_SRGB", srgb ? L"1" : nullptr);
      txk_vr_i = vr && !srgb ? i : -1;
      {
        std::error_code ec;
        txk_vr_log_before = fs::last_write_time(xr_log, ec);
        if (ec) txk_vr_log_before = {};
      }
      // (both modes share the data folder: one save; VR renders through his txk_openxr_probe.exe host)
      std::wstring cmd = L"\"" + exe.wstring() + L"\" --launch " + (vr ? L"vr" : L"monitor") + L" --source \"" + dir.wstring() +
                         L"\" --data-dir \"" + (udir / "txk_pc").wstring() + L"\"";
      // The settings its menu keeps for the next start (src\txkpc\txkpc_helper.cpp): the halo and the game speed.
      const fs::path own = udir / "txkpc_settings.txt";
      if (FileSetting(own, "halo", "t4k") == "original" && fs::exists(dir / "Assets" / "TheDot64.dds"))
        cmd += L" --halo \"" + (dir / "Assets" / "TheDot64.dds").wstring() + L"\"";
      if (FileSetting(own, "gameplay_hz", "60") == "75") cmd += L" --gameplay-hz 75";
      // Our helper (the menu on Back, the bindings, the volume): xinput1_3.dll into the game copy his launcher makes
      // there (it leaves other files alone); the game loads it from its own folder.
      // userdata\logs\txk_pc_start.log: what this start did (the Deck showed no menu and nothing told why).
      std::string start_log;
      {
        std::error_code ec;
        const fs::path helper = base / "txkpc" / "xinput1_3.dll", game_dir = udir / "txk_pc" / "Game";
        start_log += "helper " + PathUtf8(helper) + (fs::exists(helper, ec) ? " found\n" : " NOT FOUND\n");
        if (fs::exists(helper, ec) && !std::getenv("LAUNCHER_DRY_URL")) {   // (tests: nothing written)
          fs::create_directories(game_dir, ec);
          fs::copy_file(helper, game_dir / "xinput1_3.dll", fs::copy_options::overwrite_existing, ec);
          if (ec) std::fprintf(stderr, "launcher: TxK PC beta helper not copied: %s\n", ec.message().c_str());
          start_log += "copied to " + PathUtf8(game_dir / "xinput1_3.dll") + ": " + (ec ? ec.message() : "ok") + "\n";
        }
      }
      // Under Wine (the Deck) Wine's own xinput1_3 would be used, not our helper: no menu (owner, 2026-12-04).
      WineOverride wine(L"xinput1_3=n,b");
      // ... which didn't reach the game on the Deck: Wine's registry setting for its programs does (the game, and the
      // fixed-base copy the helper restarts it as)
      for (const wchar_t* game_exe : {L"TxK-Desktop.exe", L"TxK-Desktop.fixed.exe", L"TxK-Stereo-Capture.exe"})
        start_log += WineAppOverride(game_exe, L"xinput1_3", L"native,builtin");
      {
        start_log += std::string("under Wine: ") + (UnderWine() ? "yes" : "no") + "\n";
        std::vector<wchar_t> d(32768);
        if (GetEnvironmentVariableW(L"WINEDEBUG", d.data(), DWORD(d.size())) > 0)
          start_log += "WINEDEBUG=" + PathUtf8(fs::path(d.data())) + "\n";
        std::vector<wchar_t> b(32768);
        if (GetEnvironmentVariableW(L"WINEDLLOVERRIDES", b.data(), DWORD(b.size())) > 0)
          start_log += "WINEDLLOVERRIDES=" + PathUtf8(fs::path(b.data())) + "\n";
        else
          start_log += "WINEDLLOVERRIDES not set\n";
        if (vr) start_log += std::string("VR colour: ") + (srgb ? "sRGB (TXK_OPENXR_SRGB=1)" : "his default") + "\n";
        start_log += "run " + PathUtf8(fs::path(cmd)) + "\n";
        std::error_code ec;
        fs::create_directories(udir / "logs", ec);
        if (std::FILE* f = _wfopen((udir / "logs" / "txk_pc_start.log").c_str(), L"wb")) {
          std::fwrite(start_log.data(), 1, start_log.size(), f);
          std::fclose(f);
        }
      }
      if (std::getenv("LAUNCHER_DRY_URL")) {   // tests: don't really start it
        std::fprintf(stderr, "launcher: would run %s\n", PathUtf8(fs::path(cmd)).c_str());
        return;
      }
      starting = std::string("STARTING ") + g.title + "...";
      draw_starting();
      AllowSetForegroundWindow(ASFW_ANY);
      STARTUPINFOW si{};
      si.cb = sizeof(si);
      PROCESS_INFORMATION pi{};
      const std::wstring wdir = dir.wstring();
      if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, wdir.c_str(), &si, &pi)) {
        starting.clear();
        message = "could not start TxKLauncher.exe";
        return;
      }
      CloseHandle(pi.hThread);
      child = pi.hProcess;   // (it waits for the game and ends with it)
      // its patched copy of the game, whose window comes to the front (in VR the picture is in the headset; the pad
      // is read through XInput, which needs no focus)
      child_window_exe = vr ? L"TxK-Stereo-Capture.exe" : L"TxK-Desktop.exe";
      child_started = SDL_GetTicksNS();
      child_pushed = 0;
      return;
    }
    if (std::getenv("LAUNCHER_DRY_URL")) {   // tests: don't really start it (2026-12-08: one started t2k_native.exe)
      std::fprintf(stderr, "launcher: would run %s --from-launcher%ls\n", PathUtf8(base / g.target).c_str(), g.args.c_str());
      return;
    }
    // The launcher stays underneath the game: draw "Starting ..." first (a black screen while the game loads).
    starting = std::string("STARTING ") + g.title + "...";
    draw_starting();
    child = StartProgram(base / g.target, g.args);
    if (!child) {
      starting.clear();
      message = std::string("could not start ") + g.target;
      return;
    }
    child_started = SDL_GetTicksNS();
    child_pushed = 0;
  };
  // ---- Steam: add the collection (Y) / its library art ----
  wchar_t self_buf[MAX_PATH] = {};
  GetModuleFileNameW(nullptr, self_buf, MAX_PATH);
  const fs::path self_exe(self_buf);
  // ---- MORE LLAMASOFT: the list (A on its panel), A on a row opens the page ----
  bool more_open = false;
  int more_sel = 0;
  std::string more_msg;
  {
    std::vector<lview::MoreItem> items;
    for (const MoreGame& m : kMore)
      items.push_back({m.key, m.title, m.line, m.app ? "OPEN ITS STEAM PAGE" : "OPEN THE PROJECT PAGE (GITHUB)"});
    lview::SetMore(items, kMoreFirstOurs);
  }
  auto more_move = [&](int d) {
    more_sel = std::clamp(more_sel + d, 0, int(std::size(kMore)) - 1);
    more_msg.clear();
  };
  auto more_link = [&] {   // Steam pages in the Steam client when there is one (on the Deck: always), else the browser
    const MoreGame& m = kMore[more_sel];
    std::string url = m.url;
    if (m.app && (UnderWine() || !SteamRoots().empty())) url = std::string("steam://store/") + m.app;
    else if (!m.app && UnderWine()) url = "steam://openurl/" + url;   // (gaming mode: Steam's own browser)
    if (std::getenv("LAUNCHER_DRY_URL")) std::fprintf(stderr, "launcher: would open %s\n", url.c_str());
    else if (!SDL_OpenURL(url.c_str())) { more_msg = "could not open " + url; return; }
    more_msg = m.app ? "opening the Steam page..." : "opening the project page...";
  };
  const fs::path steam_art = fs::exists(base / "steam_art") ? base / "steam_art" : base / ".." / "art" / "steam";
  steamsc::Shortcut shortcut;
  uint64_t steam_confirm_until = 0;   // "press Y again" (Steam is running and has to close)
  auto refresh_steam = [&] {
    shortcut = steamsc::Find(SteamRoots(), self_exe.filename().wstring());
    std::string hint;
    if (!shortcut.config.empty() && fs::exists(steam_art)) {
      if (shortcut.found) hint = "Y  STEAM ART";
      else if (!UnderWine()) hint = "Y  ADD TO STEAM";
    }
    lview::SetExtraHint(hint);
  };
  refresh_steam();
  // X / F: the selected entry's web page (TxK's PC beta: Frogacuda's repo), in the browser
  auto open_page = [&] {
    if (sel < 0 || sel >= int(games.size()) || games[sel].page.empty()) return;
    message = SDL_OpenURL(games[sel].page.c_str()) ? "opening " + games[sel].page : "could not open " + games[sel].page;
  };
  auto steam_button = [&] {
    message.clear();
    if (shortcut.config.empty()) { message = "Steam not found"; return; }
    if (!fs::exists(steam_art)) { message = "no steam_art folder next to the launcher"; return; }
    if (shortcut.found) {   // in Steam already: the art only (Steam may run)
      const std::string err = steamsc::WriteArt(shortcut, steam_art);
      message = err.empty() ? "Steam art set - Steam shows it after a restart" : err;
      return;
    }
    if (UnderWine()) {   // the Deck: it runs from Steam, so it is in there under another name or account
      message = "add TempestCollection.exe to Steam in desktop mode";
      return;
    }
    const fs::path steam_exe = SteamExePath();
    bool reopen = false;
    HANDLE running_steam = std::getenv("LAUNCHER_STEAM_NOT_RUNNING") ? nullptr : FindProcess(L"steam.exe");   // (tests)
    if (HANDLE h = running_steam) {   // Steam keeps the list in memory: it has to close first
      CloseHandle(h);
      const uint64_t now = SDL_GetTicksNS();
      if (now > steam_confirm_until) {
        steam_confirm_until = now + 6000000000ull;
        message = "Steam closes for a moment to add it - press Y again";
        return;
      }
      steam_confirm_until = 0;
      if (steam_exe.empty() || !RunDetached(steam_exe, L"-shutdown")) { message = "could not close Steam"; return; }
      const uint64_t t0 = SDL_GetTicksNS();
      bool closed = false;
      while (SDL_GetTicksNS() - t0 < 40000000000ull) {   // up to 40 s
        lview::DrawStarting(ren, -1, "CLOSING STEAM...");
        SDL_RenderPresent(ren);
        SDL_Event e;
        while (SDL_PollEvent(&e)) {}
        SDL_Delay(250);
        HANDLE s = FindProcess(L"steam.exe");
        if (!s) { closed = true; break; }
        CloseHandle(s);
      }
      if (!closed) { message = "Steam did not close - try again with Steam closed"; return; }
      SDL_Delay(1000);   // (its last writes)
      reopen = true;
    }
    std::string err = steamsc::Add(shortcut, "Tempest Collection", self_exe, self_exe);
    if (err.empty()) err = steamsc::WriteArt(shortcut, steam_art);
    if (reopen && !steam_exe.empty()) RunDetached(steam_exe, L"");
    message = err.empty() ? "added to Steam as Tempest Collection" : err;
    refresh_steam();
  };

  int pending = -1;   // a game to start once the start warp has played
  // ---- Tempest 3000's disc: on starting it, compress the .iso (asked once), then delete the .iso (asked once) ----
  enum class Ask { None, Compress, Compressing, Delete };
  Ask ask = Ask::None;
  Ask test_last = Ask::None;   // (--answers / --prompt-shots)
  int test_frames = 0, test_answered = 0, test_shot = 0;
  int ask_game = -1;
  T3kDisc disc;
  double iso_mb = 0;
  int iso_links = 1;
  std::unique_ptr<t3kc::Job> job;
  auto go = [&](int i) {   // the start warp, then the game
    pending = i;
    lview::StartWarp(i);
    lsound::Launch(games[i].id);
  };
  // ask_start: the questions came up on starting Tempest 3000 (it starts after them; "no" = never ask again); false =
  // from the settings menu (nothing starts; "no" only closes the question).
  bool ask_start = true;
  bool disc_iso = false, disc_nuz = false;   // what is there (looked at by the questions and the settings menu)
  auto look_at_disc = [&] {
    disc = FindT3kDisc(base);
    std::error_code ec;
    disc_iso = !disc.iso.empty() && fs::exists(disc.iso, ec);
    disc_nuz = !disc.nuz.empty() && fs::exists(disc.nuz, ec);
    if (disc_iso) {
      iso_mb = double(fs::file_size(disc.iso, ec)) / 1e6;
      iso_links = t3kc::LinkCount(disc.iso);
    }
  };
  auto disc_question = [&](int i) {   // true: a question is up (the game starts after it)
    if (std::strcmp(games[i].id, "t3k") != 0) return false;
    look_at_disc();
    if (disc_iso && !disc_nuz && settings::Num("t3k_offer_compress", 1) != 0) ask = Ask::Compress;
    else if (disc_iso && disc_nuz && settings::Num("t3k_offer_delete", 1) != 0) ask = Ask::Delete;
    else return false;
    ask_game = i;
    ask_start = true;
    return true;
  };
  auto t3k_index = [&] {   // (the questions' colour; -1 when it is hidden)
    for (int k = 0; k < int(games.size()); ++k)
      if (std::strcmp(games[k].id, "t3k") == 0) return k;
    return -1;
  };
  auto answer = [&](bool yes) {   // A = yes, B = no (while compressing: B cancels)
    const int i = ask_game;
    if (ask == Ask::Compress) {
      if (yes) {
        job = std::make_unique<t3kc::Job>();
        t3kc::Start(job.get(), disc.iso, disc.nuz, base / "libsndfile_x64.dll");
        ask = Ask::Compressing;
      } else {
        ask = Ask::None;
        if (ask_start) {
          settings::Save("t3k_offer_compress", "0");
          go(i);
        }
      }
    } else if (ask == Ask::Compressing) {
      if (!yes && job) job->cancel = true;
    } else if (ask == Ask::Delete) {
      if (yes) {
        std::error_code ec;
        fs::remove(disc.iso, ec);
        message = ec ? "could not delete the disc image: " + ec.message() : "deleted " + disc.iso.filename().string();
        if (!ec && Lower(disc.iso.extension().string()) == ".mdf") {   // its .mds (the layout) is no use alone
          std::error_code ec2;
          fs::remove(fs::path(disc.iso).replace_extension(".mds"), ec2);
        }
      } else if (ask_start) {
        settings::Save("t3k_offer_delete", "0");
      }
      ask = Ask::None;
      if (ask_start) go(i);
    }
  };
  auto move = [&](int d) {
    if (pending >= 0) return;
    const int was = sel;
    sel = std::clamp(sel + d, 0, int(games.size()) - 1);
    if (sel != was) lsound::Move(games[sel].id);
    message.clear();
  };
  // A / Enter: the warp, then the start - straight away when it can't start (its message instead) or opens the store.
  auto request_start = [&](int i) {
    if (pending >= 0) return;
    const Game& g = games[i];
    if (g.kind == Kind::Promo) {
      more_open = true;
      more_msg.clear();
      return;
    }
    if (g.store || (!g.status.empty() && g.status != "setup needed")) {
      start(i);
      return;
    }
    if (ask != Ask::None || disc_question(i)) return;
    go(i);
  };
  // UP / DOWN: the selected game's variant (Space Giraffe's flavour; TxK: PS Vita / the 2015 PC beta; arcade
  // Tempest: rev 3 / Tempest Tubes; Tempest 2000: Jaguar / native).
  auto variant = [&](int d) {
    if (std::strcmp(games[sel].id, "t2k") == 0 && !games[sel].variant.empty()) {   // Jaguar / native
      // Jaguar / native / TEMPEST 2500 (below native)
      const char* const versions[] = {"jaguar", "native", "t2500"};
      const int at = int(std::find(std::begin(versions), std::end(versions), T2kVersion()) - std::begin(versions));
      settings::Save("t2k_version", versions[((at + (d < 0 ? -1 : 1)) % 3 + 3) % 3]);
      reload_games();
      message.clear();
      return;
    }
    if (std::strcmp(games[sel].id, "t81") == 0) {   // rev 3 / Tempest Tubes (t81.exe's own setting)
      SaveFileSetting(T81Settings(base), "version", T81Version(base) == "temptube" ? "tempest" : "temptube");
      reload_games();
      message.clear();
      return;
    }
    if (std::strcmp(games[sel].id, "txk") == 0 && !games[sel].variant.empty()) {
      std::vector<std::string> versions = {"vita", "pc"};
      if (OpenXrRuntime() || TxkVersion() == "vr") versions.push_back("vr");
      const int n = int(versions.size());
      const int at = int(std::find(versions.begin(), versions.end(), TxkVersion()) - versions.begin());
      settings::Save("txk_version", versions[((at + (d < 0 ? -1 : 1)) % n + n) % n]);
      reload_games();
      message.clear();
      return;
    }
    if (std::strcmp(games[sel].target, kSteamAppSG) != 0) return;
    settings::Save("sg_flavour", settings::Str("sg_flavour", "acid") == "acid" ? "nuxx" : "acid");
    lview::SetEntries(ViewEntries(games));
    message.clear();
  };
  stick_y = 0.f;
  float stick_x = 0.f;

  // ---- the settings menu (Back / Esc), the games' shared one in the launcher's colour ----
  {
    menu::SetAccent(1.f, 80 / 255.f, 1.f);   // the header's magenta
    menu::SetPausedNote(false);
    menu::Page p;
    p.Button("Resume", menu::kClose, true);
    p.Header("SOUND");
    p.Choice("Master volume (every game)", "master_volume",
             {"0", "0.1", "0.2", "0.3", "0.4", "0.5", "0.6", "0.7", "0.8", "0.9", "1", "1.1", "1.2", "1.3", "1.4", "1.5"},
             {"Off", "10%", "20%", "30%", "40%", "50%", "60%", "70%", "80%", "90%", "100%", "110%", "120%", "130%",
              "140%", "150%"})->def_value = "1";
    p.Choice("Even out the games' loudness", "even_loudness", {"1", "0"}, {"On", "Off"});
    p.Choice("Launcher sounds", "sting_volume", {"0", "0.25", "0.5", "0.75", "1"}, {"Off", "25%", "50%", "75%", "Full"})
        ->def_value = "1";
    p.Header("LAUNCHER");
    p.Button("Fullscreen", menu::kToggleFullscreen);
    p.Choice("Background motion", "motion", {"full", "reduced", "still"}, {"Full", "Reduced", "Still"});
    p.Choice("Hide games that can't start here", "hide_missing", {"0", "1"}, {"Off", "On"});
    p.Header("TEMPEST 3000 DISC");
    p.items.back().when = [&] { return disc_iso; };   // (nothing to do without the .iso)
    p.Button("Compress the disc now", kCompressDisc, true)->when = [&] { return disc_iso && !disc_nuz; };
    p.Button("Delete the original disc image", kDeleteIso, true)->when = [&] { return disc_iso && disc_nuz; };
    p.Button("Ask about the disc again on start", kAskDiscAgain)->when = [&] {
      return disc_iso && (settings::Num("t3k_offer_compress", 1) == 0 || settings::Num("t3k_offer_delete", 1) == 0);
    };
    p.Header("TEMPEST 4000");   // (its helper reads them at the game's start: t4k_helper.txt)
    p.Choice("Skip the Atari video", "t4k_skip_intro", {"0", "1"}, {"Off", "On"});
    // A USB spinner / trackball / mouse turns the claw, with the pad. Mouse buttons: left fire, right jump, middle
    // Superzapper.
    p.Number("Spinner / mouse (0 = off)", "t4k_mouse", 0, 5, 0.05, "%.2fx", 1);
    auto t4k_mouse_on = [] { return settings::Num("t4k_mouse", 1) > 0; };
    p.Choice("  Spinner direction", "t4k_mouse_reverse", {"0", "1"}, {"Normal", "Reversed"})->when = t4k_mouse_on;
    // The claw's top speed from the mouse (lanes a second; 45 = 0.75 a 60 Hz frame, as T2K's), or none (Unlocked, the
    // default: owner 2026-12-12).
    p.Choice("  Top speed", "t4k_mouse_speed", {"15", "30", "45", "60", "90", "0"},
             {"15 lanes/s", "30 lanes/s", "45 lanes/s", "60 lanes/s", "90 lanes/s", "Unlocked"})->def_value = "0";
    p.items.back().when = t4k_mouse_on;
    // What each mouse button does (the helper presses the game's own pad buttons for it).
    for (const auto& [label, key, def] :
         {std::tuple<const char*, const char*, const char*>{"  Mouse 1 (left)", "t4k_mouse_left", "fire"},
          {"  Mouse 2 (right)", "t4k_mouse_right", "jump"}, {"  Mouse 3 (middle)", "t4k_mouse_middle", "zap"},
          {"  Mouse 4 (side, back)", "t4k_mouse_x1", "none"}, {"  Mouse 5 (side, forward)", "t4k_mouse_x2", "none"}}) {
      p.Choice(label, key, {"fire", "jump", "zap", "pause", "menu", "none"},
               {"Fire", "Jump", "Superzapper", "Pause", "Menu", "Nothing"})->def_value = def;
      p.items.back().when = t4k_mouse_on;
    }
    p.Header("GAMES FROM OUTSIDE STEAM");   // (Amazon, GOG, a backup: the launcher runs the program itself)
    p.Button("Space Giraffe: choose its program (.exe)", kPickSG, true);
    p.Button("  Space Giraffe: use Steam's again", kSteamSG)->when = [] { return !settings::Str("sg_exe", "").empty(); };
    p.Button("Tempest 4000: choose its program (.exe)", kPickT4K, true);
    p.Button("  Tempest 4000: use Steam's again", kSteamT4K)->when = [] { return !settings::Str("t4k_exe", "").empty(); };
    p.Header("");
    p.ResetAll();
    p.Button("Quit the collection", menu::kQuit, true);
    menu::SetPage("TEMPEST COLLECTION - SETTINGS", std::move(p));
  }
  std::string hide_was = settings::Str("hide_missing", "0");
  auto apply_settings = [&] {   // every frame: what the menu may have changed
    lsound::SetVolume(float(settings::Num("sting_volume", 1) * settings::Num("master_volume", 1)));
    const std::string m = settings::Str("motion", "full");
    lview::SetMotion(m == "still" ? 0.f : m == "reduced" ? 0.35f : 1.f);
    const std::string hide = settings::Str("hide_missing", "0");
    if (hide != hide_was) {
      hide_was = hide;
      reload_games();
    }
  };
  auto open_menu = [&] {
    look_at_disc();
    menu::Open(menu_test == 2);
  };
  auto ask_from_menu = [&](Ask a) {
    look_at_disc();
    if (!disc_iso || (a == Ask::Delete && !disc_nuz)) return;
    ask = a;
    ask_start = false;
    ask_game = t3k_index();
  };
  if (menu_test) open_menu();
  if (more_test >= 0) {
    more_open = true;
    more_sel = std::min(more_test, int(std::size(kMore)) - 1);
  }

  if (autostart >= 0 && autostart < int(games.size())) start(autostart);
  if (steam_button_arg) {
    steam_button();
    std::fprintf(stderr, "launcher: steam button: %s\n", message.c_str());
  }
  HWND me = static_cast<HWND>(
      SDL_GetPointerProperty(SDL_GetWindowProperties(win), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
  // After a game exits: keep taking the front back for a few seconds (Steam raises its own window just after its
  // game closes), until we have held it for a moment.
  uint64_t reclaim_until = 0, reclaim_last = 0, front_since = 0;
  auto reclaim_front = [&] {
    reclaim_until = SDL_GetTicksNS() + 6000000000ull;
    reclaim_last = front_since = 0;
  };
  while (running) {
    RedetectReturnedPads();
    if (reclaim_until && !child && !steam_wait) {
      const uint64_t now = SDL_GetTicksNS();
      if (now > reclaim_until) {
        reclaim_until = 0;
      } else if (GetForegroundWindow() == me) {
        if (!front_since) front_since = now;
        else if (now - front_since > 1500000000ull) reclaim_until = 0;   // held: done
      } else if (now - reclaim_last > 250000000ull) {
        front_since = 0;
        reclaim_last = now;
        SDL_RaiseWindow(win);
        const bool ok = ForceForeground(me);
        if (autostart >= 0) std::fprintf(stderr, "launcher: taking the front back: %s\n", ok ? "ok" : "refused");
      }
    }
    if (steam_wait && !child) {   // Steam is starting a game: wait for its program (60 s; Esc gives up)
      SDL_Delay(100);
      bool give_up = SDL_GetTicksNS() - steam_wait_start > 60000000000ull;
      SDL_Event e;
      while (SDL_PollEvent(&e)) {
        if (e.type == SDL_EVENT_GAMEPAD_ADDED) SDL_OpenGamepad(e.gdevice.which);
        if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_ESCAPE) give_up = true;
      }
      if (HANDLE h = FindProcess(steam_wait)) {
        child = h;
        child_started = SDL_GetTicksNS();
        child_pushed = 0;
        steam_wait = nullptr;
        if (autostart >= 0) std::fprintf(stderr, "launcher: Steam game's program found\n");
      } else if (give_up) {
        steam_wait = nullptr;
        starting.clear();
        message = "the game did not start (Steam)";
      } else {
        draw_starting();
      }
      continue;
    }
    if (child) {   // a game is running on top: give it the front, wait for it, then come back
      if (WaitForSingleObject(child, 50) == WAIT_OBJECT_0) {
        CloseHandle(child);
        child = nullptr;
        if (const int vr_i = txk_vr_i; vr_i >= 0) {   // a VR start of the PC beta: the colour format refused?
          txk_vr_i = -1;
          const fs::path xr_log = udir / "txk_pc" / "openxr.log";
          std::error_code ec;
          const auto t = fs::last_write_time(xr_log, ec);
          std::ifstream f(xr_log, std::ios::binary);
          const std::string text((std::istreambuf_iterator<char>(f)), {});
          if (!ec && t != txk_vr_log_before &&
              // (LAUNCHER_TEST_VR_RETRY_ON=<text>, tests: retry on another line - without a headset his probe stops
              // at "Enumerate runtime extensions")
              text.find(std::getenv("LAUNCHER_TEST_VR_RETRY_ON") ? std::getenv("LAUNCHER_TEST_VR_RETRY_ON")
                                                                  : "does not support the selected TxK projection color format") !=
                  std::string::npos) {
            std::fprintf(stderr, "launcher: VR colour format refused - starting again with sRGB\n");
            SaveFileSetting(udir / "txk_pc_vr.txt", "color", "srgb");
            start(vr_i);
            continue;
          }
        }
        starting.clear();
        reload_games();
        SDL_RaiseWindow(win);
        ForceForeground(me);
        reclaim_front();
        ignore_until = SDL_GetTicksNS() + 400000000ull;
      } else {
        // Its window to the front when it appears, and once more a second later (after it goes fullscreen).
        const uint64_t t = SDL_GetTicksNS() - child_started;
        auto game_window = [&]() -> HWND {
          if (!child_window_exe) return FindProcessWindow(GetProcessId(child));
          // (the TxK PC beta's helper may run the game from a copy beside it: TxK-Desktop.fixed.exe)
          std::wstring fixed(child_window_exe);
          fixed.insert(fixed.size() - 4, L".fixed");
          HANDLE p = FindProcess(fixed.c_str());
          if (!p) p = FindProcess(child_window_exe);
          if (!p) return nullptr;
          const HWND w = FindProcessWindow(GetProcessId(p));
          CloseHandle(p);
          return w;
        };
        if (child_pushed < 2 && t < 20000000000ull && (child_pushed == 0 || t > child_first_push + 1000000000ull)) {
          if (HWND h = game_window()) {
            const BOOL ok = SetForegroundWindow(h);
            if (autostart >= 0)
              std::fprintf(stderr, "launcher: game window to the front at %.2f s: %s, foreground is %s\n", t / 1e9,
                           ok ? "ok" : "refused", GetForegroundWindow() == h ? "the game" : "not the game");
            if (child_pushed++ == 0) child_first_push = t;
          }
        }
        // While we (the screen underneath) still have the front in its first 30 s, the game's window gets it - for
        // games whose window comes late or is replaced (Steam games: dialogs first, then the game's own window).
        // Never taken from another program the player switched to.
        const uint64_t now = SDL_GetTicksNS();
        if (t < 30000000000ull && now - last_push > 500000000ull && GetForegroundWindow() == me) {
          if (HWND h = game_window()) {
            last_push = now;
            const BOOL ok = SetForegroundWindow(h);
            if (autostart >= 0)
              std::fprintf(stderr, "launcher: launcher in front at %.2f s, game window pushed: %s\n", t / 1e9,
                           ok ? "ok" : "refused");
          }
        }
      }
      SDL_Event e;
      while (SDL_PollEvent(&e)) {
        if (e.type == SDL_EVENT_GAMEPAD_ADDED) SDL_OpenGamepad(e.gdevice.which);
      }
      continue;
    }
    if (deck_exe && SDL_GetTicksNS() - deck_check > 1000000000ull) {   // the Deck: is the Steam game still running?
      deck_check = SDL_GetTicksNS();
      if (LinuxProcessRunning(deck_exe)) {
        if (!deck_seen && autostart >= 0) std::fprintf(stderr, "launcher: Steam game seen in the Linux process list\n");
        deck_seen = true;
        deck_misses = 0;
      } else if (deck_seen && ++deck_misses >= 2) {   // gone (twice, so not a restart in between): back to us
        deck_exe = nullptr;
        bg_ok = true;
        message.clear();
        reload_games();
        SDL_RaiseWindow(win);
        ForceForeground(me);
        reclaim_front();
        ignore_until = SDL_GetTicksNS() + 400000000ull;
        if (autostart >= 0) std::fprintf(stderr, "launcher: Steam game ended, launcher to the front\n");
      } else if (!deck_seen && SDL_GetTicksNS() - deck_start > 90000000000ull) {
        deck_exe = nullptr;   // never seen (the list can't be read here): a screen tap gives the launcher focus
        if (autostart >= 0) std::fprintf(stderr, "launcher: Steam game never seen - not watched\n");
      }
    }
    // Input is ours when the window has focus, or (the Deck) when no Steam game may be running.
    const bool focused = (SDL_GetWindowFlags(win) & SDL_WINDOW_INPUT_FOCUS) != 0;
    const bool pad_ours = !(deck_exe && deck_seen) && (focused || bg_ok);
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      const bool live = SDL_GetTicksNS() >= ignore_until && (e.type == SDL_EVENT_KEY_DOWN ? focused : pad_ours);
      if (e.type == SDL_EVENT_QUIT) running = false;
      else if (e.type == SDL_EVENT_GAMEPAD_ADDED) SDL_OpenGamepad(e.gdevice.which);
      else if (menu::IsOpen()) {   // the menu reads the held state itself (below)
      } else if (more_open) {   // the MORE LLAMASOFT list: up / down, A opens the page, B / Back / Esc closes
        if (e.type == SDL_EVENT_KEY_DOWN && live) {
          switch (e.key.scancode) {
            case SDL_SCANCODE_UP: more_move(-1); break;
            case SDL_SCANCODE_DOWN: more_move(1); break;
            case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: case SDL_SCANCODE_SPACE: more_link(); break;
            case SDL_SCANCODE_ESCAPE: case SDL_SCANCODE_BACKSPACE: more_open = false; break;
            default: break;
          }
        } else if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && live) {
          switch (e.gbutton.button) {
            case SDL_GAMEPAD_BUTTON_DPAD_UP: more_move(-1); break;
            case SDL_GAMEPAD_BUTTON_DPAD_DOWN: more_move(1); break;
            case SDL_GAMEPAD_BUTTON_SOUTH: more_link(); break;
            case SDL_GAMEPAD_BUTTON_EAST: case SDL_GAMEPAD_BUTTON_BACK: more_open = false; break;
            default: break;
          }
        } else if (e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY && live) {
          const float v = e.gaxis.value / 32767.f;   // one row per push past half way
          if ((v > 0.5f && stick_y <= 0.5f) || (v < -0.5f && stick_y >= -0.5f)) more_move(v > 0 ? 1 : -1);
          stick_y = v;
        }
      } else if (ask != Ask::None) {   // a question: A / Enter yes, B / Esc no
        const bool key = e.type == SDL_EVENT_KEY_DOWN && live, btn = e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && live;
        if ((key && (e.key.scancode == SDL_SCANCODE_RETURN || e.key.scancode == SDL_SCANCODE_KP_ENTER)) ||
            (btn && e.gbutton.button == SDL_GAMEPAD_BUTTON_SOUTH))
          answer(true);
        else if ((key && (e.key.scancode == SDL_SCANCODE_ESCAPE || e.key.scancode == SDL_SCANCODE_BACKSPACE)) ||
                 (btn && e.gbutton.button == SDL_GAMEPAD_BUTTON_EAST))
          answer(false);
      } else if (e.type == SDL_EVENT_KEY_DOWN && live) {
        switch (e.key.scancode) {
          case SDL_SCANCODE_LEFT: move(-1); break;
          case SDL_SCANCODE_RIGHT: move(1); break;
          case SDL_SCANCODE_UP: variant(-1); break;
          case SDL_SCANCODE_DOWN: variant(1); break;
          case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: case SDL_SCANCODE_SPACE: request_start(sel); break;
          case SDL_SCANCODE_S: steam_button(); break;
          case SDL_SCANCODE_F: open_page(); break;
          case SDL_SCANCODE_ESCAPE: if (!e.key.repeat && pending < 0) open_menu(); break;
          case SDL_SCANCODE_F11: {
            const bool on = !(SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN);
            SDL_SetWindowFullscreen(win, on);
            settings::Save("fullscreen", on ? "1" : "0");
            break;
          }
          default: break;
        }
      } else if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && live) {
        switch (e.gbutton.button) {
          case SDL_GAMEPAD_BUTTON_DPAD_LEFT: move(-1); break;
          case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: move(1); break;
          case SDL_GAMEPAD_BUTTON_DPAD_UP: variant(-1); break;
          case SDL_GAMEPAD_BUTTON_DPAD_DOWN: variant(1); break;
          case SDL_GAMEPAD_BUTTON_SOUTH: case SDL_GAMEPAD_BUTTON_START: request_start(sel); break;
          case SDL_GAMEPAD_BUTTON_NORTH: steam_button(); break;
          case SDL_GAMEPAD_BUTTON_WEST: open_page(); break;
          case SDL_GAMEPAD_BUTTON_EAST: running = false; break;
          case SDL_GAMEPAD_BUTTON_BACK: if (pending < 0) open_menu(); break;
          default: break;
        }
      } else if (e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY && live) {
        const float v = e.gaxis.value / 32767.f;   // one flavour change per push past half way
        if ((v > 0.5f && stick_y <= 0.5f) || (v < -0.5f && stick_y >= -0.5f)) variant(v > 0 ? 1 : -1);
        stick_y = v;
      } else if (e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX && live) {
        const float v = e.gaxis.value / 32767.f;   // one step per push past half way
        if (v > 0.5f && stick_x <= 0.5f) move(1);
        if (v < -0.5f && stick_x >= -0.5f) move(-1);
        stick_x = v;
      }
    }

    if (menu::IsOpen()) {
      const menu::Nav nav = pad_ours ? menu::ReadNav(FirstPad(), focused ? SDL_GetKeyboardState(nullptr) : nullptr)
                                     : menu::Nav{};
      const int action = menu::Update(nav, SDL_GetTicksNS());
      switch (action) {
        case menu::kQuit: running = false; break;
        case menu::kToggleFullscreen: {
          const bool on = !(SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN);
          SDL_SetWindowFullscreen(win, on);
          settings::Save("fullscreen", on ? "1" : "0");
          break;
        }
        case kCompressDisc: ask_from_menu(Ask::Compress); break;
        case kDeleteIso: ask_from_menu(Ask::Delete); break;
        case kPickSG:
        case kPickT4K: {
          const char* app = action == kPickSG ? kSteamAppSG : kSteamAppT4K;
          {
            std::lock_guard<std::mutex> hold(g_pick.lock);
            g_pick.app = app;
            g_pick.done = false;
          }
          static const SDL_DialogFileFilter filter[] = {{"Programs (*.exe)", "exe"}};
          // start where it was, or in a usual place for it
          bool gone = false;
          fs::path at = OwnCopy(app, true, &gone);
          std::error_code ec;
          if (at.empty())
            for (const char* d : {"C:\\Amazon Games\\Library", "C:\\GOG Games", "C:\\Program Files (x86)\\GOG Galaxy\\Games"})
              if (fs::is_directory(d, ec)) { at = fs::path(d) / ""; break; }
          const std::string from = at.empty() ? "" : PathUtf8(at);
          SDL_ShowOpenFileDialog(OnExePicked, nullptr, win, filter, 1, from.empty() ? nullptr : from.c_str(), false);
          break;
        }
        case kSteamSG:
        case kSteamT4K:
          settings::Save(action == kSteamSG ? "sg_exe" : "t4k_exe", "");
          reload_games();
          menu::Toast(std::string(action == kSteamSG ? "Space Giraffe" : "Tempest 4000") + " starts in Steam again",
                      SDL_GetTicksNS());
          break;
        case kAskDiscAgain:
          settings::Save("t3k_offer_compress", "1");
          settings::Save("t3k_offer_delete", "1");
          menu::Toast("Tempest 3000 asks about its disc again", SDL_GetTicksNS());
          break;
        default: break;
      }
      if (!menu::IsOpen()) ignore_until = SDL_GetTicksNS() + 150000000ull;   // (the closing press is not for us)
    }
    apply_settings();
    {   // a program chosen in the file dialog
      std::string app, path;
      {
        std::lock_guard<std::mutex> hold(g_pick.lock);
        if (g_pick.done) {
          g_pick.done = false;
          app = g_pick.app;
          path = g_pick.path;
        }
      }
      if (!path.empty()) {
        settings::Save(OwnExeKey(app.c_str()), path);
        reload_games();
        const bool sg = app == kSteamAppSG;
        message = std::string(sg ? "SPACE GIRAFFE" : "TEMPEST 4000") + " starts " + PathUtf8(Utf8Path(path).filename()) +
                  " (not Steam)";
        const wchar_t* expect = SteamExe(app.c_str());
        if (_wcsicmp(Utf8Path(path).filename().c_str(), expect) != 0)
          message += " - its usual program is " + PathUtf8(fs::path(expect));
      }
    }
    if (ask == Ask::Compressing && job && job->phase == 3) {   // the compression finished
      job->worker.join();
      const bool ok = job->ok;
      const std::string err = job->error;
      job.reset();
      if (ok && (!ask_start || settings::Num("t3k_offer_delete", 1) != 0)) {
        ask = Ask::Delete;
      } else {
        ask = Ask::None;
        if (ok) go(ask_game);
        else message = "Tempest 3000 disc not compressed: " + err;
      }
    }
    // the start warp has played: start the game
    if (pending >= 0 && !lview::Warping()) {
      const int i = pending;
      pending = -1;
      start(i);
      continue;
    }
    const uint64_t now_ns = SDL_GetTicksNS();
    const double dt = last_frame ? (now_ns - last_frame) / 1e9 : 1.0 / 60;
    last_frame = now_ns;
    lview::Draw(ren, sel, shot.empty() ? dt : 1.0 / 60, message);
    if (more_open) lview::DrawMore(ren, more_sel, shot.empty() ? dt : 1.0 / 60, more_msg);
    if (ask != Ask::None) {
      char mb[96];
      if (ask == Ask::Compress) {
        std::snprintf(mb, sizeof mb, "%.0f MB -> ABOUT %.0f MB", iso_mb, iso_mb * 0.263);
        lview::DrawPrompt(ren, ask_game, "COMPRESS THE TEMPEST 3000 DISC?",
                          {mb, "THE MUSIC BECOMES OGG VORBIS (ABOUT 260 KBPS).",
                           "THE GAME ITSELF IS UNCHANGED. IT TAKES A MINUTE OR TWO."},
                          ask_start ? "A  COMPRESS          B  NO - DON'T ASK AGAIN" : "A  COMPRESS          B  NOT NOW");
      } else if (ask == Ask::Compressing && job) {
        const int ph = job->phase, done = job->tracks_done;
        std::snprintf(mb, sizeof mb, "MUSIC TRACK %d OF %d", std::min(done + 1, int(job->tracks)), int(job->tracks));
        const std::string what = ph == 0 ? mb : ph == 1 ? "WRITING THE NEW DISC..." : "CHECKING IT...";
        const float prog = 0.9f * done / float(job->tracks) + (ph >= 1 ? 0.05f : 0.f) + (ph >= 2 ? 0.05f : 0.f);
        lview::DrawPrompt(ren, ask_game, "COMPRESSING TEMPEST 3000...", {what}, "B  CANCEL", prog);
      } else if (ask == Ask::Delete) {
        std::snprintf(mb, sizeof mb, "DELETING IT FREES %.0f MB.", iso_mb);
        const std::string frees = iso_links > 1
            ? "IT HAS " + std::to_string(iso_links - 1) + " MORE NAME(S) ON THIS DISK: DELETING THIS ONE FREES NOTHING."
            : std::string(mb);
        lview::DrawPrompt(ren, ask_game, "DELETE THE ORIGINAL DISC IMAGE?",
                          {disc.iso.filename().string(), "THE COMPRESSED DISC IS PLAYED EITHER WAY.", frees},
                          ask_start ? "A  DELETE          B  KEEP IT - DON'T ASK AGAIN" : "A  DELETE          B  KEEP IT");
      }
    }
    {
      int ow = 0, oh = 0;
      SDL_GetRenderOutputSize(ren, &ow, &oh);
      if (menu::Shown()) menu::Draw(ren, ow, oh);
      menu::DrawToast(ren, ow, oh, SDL_GetTicksNS());
    }
    ++frames;
    if (press_down && frames == 1) variant(1);
    if (press_start && frames == 2) request_start(sel);
    if (!menu_action.empty() && frames == 2) ask_from_menu(menu_action == "delete" ? Ask::Delete : Ask::Compress);
    if ((press_start || !menu_action.empty()) && (!answers_arg.empty() || !prompt_shots.empty()) && frames > 2) {
      if (ask != test_last) {
        test_last = ask;
        test_frames = 0;
        std::fprintf(stderr, "question %d\n", int(ask));
      }
      ++test_frames;
      const bool snap = ask != Ask::None && (test_frames == 20 || (ask == Ask::Compressing && test_frames % 300 == 0));
      if (snap && !prompt_shots.empty())
        if (SDL_Surface* img = SDL_RenderReadPixels(ren, nullptr)) {
          SDL_SaveBMP(img, (prompt_shots + std::to_string(test_shot++) + ".bmp").c_str());
          SDL_DestroySurface(img);
        }
      if ((ask == Ask::Compress || ask == Ask::Delete) && test_frames == 30 &&
          test_answered < int(answers_arg.size()))
        answer(answers_arg[test_answered++] == 'y');
      if (ask == Ask::Compressing && test_frames == 120 && test_answered < int(answers_arg.size()) &&
          answers_arg[test_answered] == 'c') {   // 'c': B (cancel) two seconds into the compression
        ++test_answered;
        answer(false);
      }
      if (ask == Ask::None && (pending >= 0 || frames > 120)) {
        std::fprintf(stderr, "end: %s; message \"%s\"\n", pending >= 0 ? games[pending].id : "no start",
                     message.c_str());
        running = false;
      }
    }
    if (!shot.empty() && frames >= 90) {
      if (SDL_Surface* img = SDL_RenderReadPixels(ren, nullptr)) {
        SDL_SaveBMP(img, shot.c_str());
        SDL_DestroySurface(img);
      }
      running = false;
    }
    SDL_RenderPresent(ren);
  }
  lview::Shutdown();
  lsound::Shutdown();
  SDL_DestroyRenderer(ren);
  SDL_DestroyWindow(win);
  SDL_Quit();
  return 0;
}
