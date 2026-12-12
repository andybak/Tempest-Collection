// txk_main.cpp - TxK (PS Vita, 2014) on PC: SDL3 front end for the Vita3K libretro core (stage 1).
//
//   txk.exe [game]                        play in a window (game: the TxK folder, e.g. PCSB00494, next to the program,
//                                         in game\, or two folders up - the repo root for build\txk.exe)
//   --headless --frames=N                 run N frames without a window, paced to real time (default 1200)
//   --shot=F:<file.bmp>                   save the picture after frame F (repeatable)
//   --press=F:<btn>[:len]                 hold a RetroPad button from frame F (default 6 frames)
//   --stick=F:x,y[:len]                   hold the left stick at x,y (-1..1) from frame F (headless)
//   --mouse=F:dx[:len]                    mouse counts (spinner) on each frame from F (default 1 frame; window runs too);
//                                         --mbutton=F:n[:len] holds mouse button n (1 left .. 5) (tests)
//   --touch=F:x,y[:len]                   touch the screen at x,y (0..1 on the picture) from frame F (headless)
//   --opt=key=value                       a core option (vita3k_...) for this run
//   --wav=<file.wav>                      dump the audio
//   --userdata=<dir>                      save folder (default userdata next to the program)
//   --setopt=F:key=value                  change a core option at frame F (headless; tests); also button_prompts= / bind_<button>=
//                                         xbox / playstation (the menu's Button prompts, saved like the menu does)
//   --reset=F                             restart the game at frame F (headless; tests)
//   --perf=<file.csv>                     per frame: wall ms, retro_run ms, GPU wait ms, picture copy ms (and in a window,
//                                         upload + present ms), new = the picture differs from the last one (the game's
//                                         own frame rate); the GPU wait is measured with a glFinish. At the end, the
//                                         process's CPU time to stderr
//   --from-launcher                       started by tempest.exe (the menu's last item says "Return to launcher")
//   --menu[=all]                          open the settings menu at start (all sections open; tests)
//   --winshot=N:<file.bmp>                save the window after N presents, then quit (tests)
//   --memdump=F:<file>                    after frame F, every allocated guest range ("VMEM", then per range u32 addr,
//                                         u32 len, bytes; headless; for memory searches, tools/txk_memsearch.py)
//   --poke=F:<addr>:<hex bytes>           before frame F, write these bytes to guest memory (hex address; tests; also in
//                                         a window). TxK's level select: 810ECE60 = the level - 1 (poke, then a right)
//   --memseq=F0:F1:<dir>:<start>:<len>    after each frame F0..F1, guest bytes start..start+len (hex) to <dir>/fNNNNN.bin
//   --peek=F0:F1:<file>:<addr>[,<addr>..]  after each frame F0..F1, the 32-bit words at these guest addresses (hex)
//                                         as text, one line per frame (headless; claw position logs). An address
//                                         p>o reads the pointer at p, plus offset o; p>o0-o1 every word o0..o1.
//                                         TxK claw: 810E6850>24 (position, float)
// Settings (userdata\txk_settings.txt): fullscreen, vsync, player_name (high scores), and any vita3k_* key is handed
// to the core as an option. Signed in to PSN, and "online" once a player name is set (SetPlayerName, SyncBoards).
// Firmware: vita_firmware\PSVUPDAT.PUP (system) and PSP2UPDAT.PUP (fonts) are linked into system\vita3k\ as
// firmware.pup / font.pup, the names the core tells the parts apart by.
// Pad (Xbox, remappable in the menu): A = Cross, B = Circle, X = Square, Y = Triangle, LB = Select, LT / RT = L / R
// (hold the claw / jump), Start = Start; fixed: d-pad, sticks, Back = settings menu (the game pauses while it is open).
// The game's prompts are rewritten to name the pad buttons (PatchPrompts): SELECT -> LB, its button symbols -> A / B /
// X / Y / LT / RT; menu "Button prompts: PlayStation" -> L1, the face symbols, L2 / R2. Both follow remapping.
// Keys: arrows, Z = Cross, X = Circle, A = Square, S = Triangle, Q / W = L / R, Enter = Start, Tab = Select,
// F11 fullscreen, Esc = settings menu.
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <windows.h>
#undef min
#undef max

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "controls.h"
#include "pads.h"
#include "menu.h"
#include "runlog.h"
#include "settings.h"
#include "volume.h"
#include "txk_menu.h"
#include "vita_pkg.h"
#include "lr_host.h"

namespace fs = std::filesystem;

namespace {

const char* kDefaults = R"(# TxK settings.

# 1 = start fullscreen (F11 toggles and saves it).
fullscreen = 1
# 1 = wait for the display when presenting (no tearing).
vsync = 1
# A system message (OK button only) whose text contains this is answered OK without being shown. Offline, TxK
# always shows "Network features are disabled" at start, and it wants a tap on the touch screen. Empty = show it.
auto_ok_dialog = Network features are disabled
# Your name on the high-score boards (up to 16 characters; the menu's Player name changes it). TxK takes it as the
# PSN name when it starts. Empty = none: the boards say "last-logged".
player_name =

# --- Core options (Vita3K): any vita3k_* key here is handed to the core; missing ones use the core's defaults ---
# Internal resolution: 1 = the Vita's 960x544, 2 = 1920x1088, 3 = 2880x1632, 4 = 3840x2176 (applies when the game
# (re)starts).
vita3k_resolution_multiplier = 1
# Anisotropic texture filtering: 1 (off), 2, 4, 8, 16.
vita3k_anisotropic_filtering = 16
# Surface sync: enabled = off (standalone Vita3K's default; the core's is to copy every frame back to the Vita's
# memory, which TxK does not need: at 4x it cost 6.5 ms a frame). disabled = copy, if a picture ever looks wrong.
vita3k_disable_surface_sync = enabled
# The "N shaders compiled" notice. OpenGL compiles the cached shaders again at every start (~0.2 s, and the graphics
# driver keeps its own cache), so the notice showed each time: off.
vita3k_compile_overlay = disabled

# How the picture reaches the window: direct = on the GPU (an OpenGL window sharing the emulator's context), copy =
# read back through the CPU and uploaded again (slower, mostly at 3x / 4x; try it if the window stays black).
present = direct

# Picture scaling to the window: smooth (bilinear) or sharp (nearest pixel).
picture_filter = sharp
)";

struct Shot { int frame; std::string path; };
struct Press { int frame; int btn; int len; };
struct StickHold { int frame; float x, y; int len; };
struct MouseMove { int frame; float dx; int len; };
struct MemDump { int frame; std::string path; };
struct Poke { int frame; uint32_t addr; std::vector<uint8_t> bytes; };
struct MemSeq { int f0, f1; std::string dir; uint32_t start, len; };
// A peeked word: at addr, or (ptr) at the pointer stored at addr plus off.
struct PeekAddr { uint32_t addr; uint32_t off; bool ptr; };
struct PeekLog { int f0, f1; std::string path; std::vector<PeekAddr> addrs; FILE* out = nullptr; };

using ReadFn = size_t (*)(uint32_t, void*, size_t);
using WriteFn = size_t (*)(uint32_t, const void*, size_t);
using RangeFn = uint32_t (*)(uint32_t, uint32_t*);

// The game's button prompts, rewritten to name the pad buttons the Vita's are on (txk_menu.cpp; remappable). The
// texts sit in the game's data (eboot.bin, loaded as is) and are overwritten in guest memory, each with a replacement
// no longer than it, zero-padded:
// - SELECT in the three prompts that name it (title options, level select mode, pause quit), and level select's
//   "& BUTTON STARTS" ('&' is the Cross symbol of the title font): exact strings, found by their bytes and terminators.
// - The Vita button symbols of its menu font, in every text that says "button": 0x84 Cross, 0x85 Circle, 0x82
//   Triangle, 0x83 Square, 0x88 / 0x89 L / R (the d-pad arrows 0x80 0x81 0x86 0x87 stay). Where a name makes a text
//   longer, a colour code (~9xxx) is dropped from it to make room.
// Menu "Button prompts" (setting button_prompts): Xbox names (A B X Y LB RB LT RT ...), or PlayStation ones: the face
// symbols for the face buttons and L1 / R1 / L2 / R2 (the Vita's SELECT, L and R are on L1, L2 and R2 by default; a
// DualShock / DualSense has no SELECT). A Vita button on no pad button keeps its own symbol.
// Tried every 120 frames until done (at most 30 tries); again after a restart of the game (g_restarts). A change of
// the mode or of the bindings (PromptKey) puts back the bytes every write replaced (g_prompt_originals) and patches
// again from the next try.
int g_restarts = 0;
bool g_patch_now = false;   // PromptsChanged: try at the next frame, not the next 120th
std::vector<std::pair<uint32_t, std::string>> g_prompt_originals;   // (guest address, the bytes before our write)

bool XboxPrompts() { return settings::Str("button_prompts", "xbox") != "playstation"; }

// The prompt name of the pad button the Vita button fn is on (title font: no symbols but its Cross, '&'); "" if on none.
std::string PromptName(int fn, bool title_font) {
  static const char* xbox[controls::kButtonCount] = {"A", "B", "X", "Y", "LB", "RB", "LT", "RT", "START", "LS", "RS"};
  static const char* ps[controls::kButtonCount] = {"\x84", "\x85", "\x83", "\x82", "L1", "R1", "L2", "R2", "START", "L3", "R3"};
  static const char* ps_title[controls::kButtonCount] = {"&", "CIRCLE", "SQUARE", "TRIANGLE", "L1", "R1", "L2", "R2",
                                                         "START", "L3", "R3"};
  const int b = txk_menu::PadButtonFor(fn);
  if (b < 0) return "";
  return XboxPrompts() ? xbox[b] : title_font ? ps_title[b] : ps[b];
}

// What the prompts say: the mode and where each Vita button is (a change patches them again).
std::string PromptKey() {
  std::string k = XboxPrompts() ? "x" : "p";
  for (int f = txk_menu::kCross; f < txk_menu::kFnCount; ++f) k += char('a' + txk_menu::PadButtonFor(f) + 1);
  return k;
}

// A text with the menu font's button symbols named for the pad, fitted into `room` bytes; empty if it can't be.
std::string NameGlyphs(const std::string& s, size_t room) {
  std::string out;
  for (char ch : s) {
    int fn = txk_menu::kNone;
    switch (static_cast<uint8_t>(ch)) {
      case 0x82: fn = txk_menu::kTriangle; break;
      case 0x83: fn = txk_menu::kSquare; break;
      case 0x84: fn = txk_menu::kCross; break;
      case 0x85: fn = txk_menu::kCircle; break;
      case 0x88: fn = txk_menu::kL; break;
      case 0x89: fn = txk_menu::kR; break;
    }
    const std::string name = fn != txk_menu::kNone ? PromptName(fn, false) : "";
    out += name.empty() ? std::string(1, ch) : name;
  }
  while (out.size() > room) {   // drop the last colour code
    size_t at = std::string::npos;
    for (size_t i = out.size(); i-- > 0;)
      if (out[i] == '~' && i + 5 <= out.size() && out[i + 1] == '9') { at = i; break; }
    if (at == std::string::npos) return "";
    out.erase(at, 5);
  }
  return out;
}

void PatchPrompts(int frame) {
  // An exact text: head + the Vita button's name + tail; `word` is the game's own (SELECT, or the title font's '&').
  struct Patch { const char* head; const char* word; const char* tail; int fn; bool done = false; };
  static std::vector<Patch> patches = {
      {"_?PRESS ~7779", "SELECT", "_? FOR OPTIONS", txk_menu::kSelect},
      {"~9999PRESS ", "SELECT", " TO CHANGE MODE", txk_menu::kSelect},
      {"~9909PRESS _1START ~9909TO RESUME OR _3", "SELECT", " ~9909TO QUIT", txk_menu::kSelect},
      // Level select, in the title font: '&' is its Cross symbol (elsewhere '&' is an ampersand, so only here).
      {"_1DIRECTIONAL BUTTONS SELECT LEVEL   ~7779", "&", "  _1BUTTON STARTS", txk_menu::kCross},
  };
  static bool glyphs_done = false;
  static int tries = 0, epoch = 0;
  if (epoch != g_restarts) {
    epoch = g_restarts;
    tries = 0;
    glyphs_done = false;
    for (auto& p : patches) p.done = false;
    g_prompt_originals.clear();   // (a restart reloads the game's own texts)
  }
  if (tries >= 30 || (frame % 120 != 119 && !g_patch_now)) return;
  g_patch_now = false;
  bool all = glyphs_done;
  for (auto& p : patches) all &= p.done;
  if (all) return;
  ++tries;
  auto rd = reinterpret_cast<ReadFn>(lr::CoreProc("llama_vita_read"));
  auto wr = reinterpret_cast<WriteFn>(lr::CoreProc("llama_vita_write"));
  auto next = reinterpret_cast<RangeFn>(lr::CoreProc("llama_vita_next_range"));
  if (!rd || !wr || !next) { tries = 30; std::fprintf(stderr, "prompts: the core can't write guest memory\n"); return; }
  auto eq = [](uint8_t a, char b) { return a == static_cast<uint8_t>(b); };   // bytes (the symbols are >= 0x80)
  // The game's own image is loaded at 0x81000000 and up; its data is a few MB at most.
  std::vector<uint8_t> buf;
  uint32_t len = 0;
  int glyph_texts = 0;
  for (uint32_t at = next(0x81000000u, &len); at && at < 0x84000000u; at = next(at + len, &len)) {
    if (len > (64u << 20)) continue;
    buf.resize(len);
    rd(at, buf.data(), len);
    bool found_here = false;
    for (auto& p : patches) {
      if (p.done) continue;
      const std::string from = std::string(p.head) + p.word + p.tail;
      const std::string want = std::string(1, '\0') + from + '\0';   // whole string: terminator before and after
      auto it = std::search(buf.begin(), buf.end(), want.begin(), want.end(), eq);
      if (it == buf.end()) continue;
      found_here = true;
      p.done = true;
      const uint32_t addr = at + uint32_t(it - buf.begin()) + 1;
      const std::string name = PromptName(p.fn, true);
      std::string out = std::string(p.head) + name + p.tail;
      if (name.empty() || name == p.word) continue;   // (says it already)
      if (out.size() > from.size()) { std::fprintf(stderr, "prompts: no room for %s at %08X\n", name.c_str(), addr); continue; }
      out.resize(from.size(), '\0');
      g_prompt_originals.push_back({addr, from});
      const bool ok = wr(addr, out.data(), out.size()) == out.size();
      std::fprintf(stderr, "prompts: %s at %08X: %.48s\n", ok ? "rewritten" : "write failed", addr, out.c_str());
    }
    // The symbols: in the range that holds the game's texts (where the SELECT prompts are), once.
    if (glyphs_done || !found_here) continue;
    glyphs_done = true;
    for (size_t i = 0; i < buf.size(); ++i) {
      const uint8_t c = buf[i];
      if (!(c == 0x82 || c == 0x83 || c == 0x84 || c == 0x85 || c == 0x88 || c == 0x89)) continue;
      size_t s = i, e = i;
      while (s > 0 && buf[s - 1]) --s;
      while (e < buf.size() && buf[e]) ++e;
      const std::string text(reinterpret_cast<const char*>(buf.data() + s), e - s);
      i = e;   // next text
      bool is_text = text.find("utton") != std::string::npos;   // "button" / "Button": a prompt, not other data
      for (char ch : text) {
        const uint8_t u = static_cast<uint8_t>(ch);
        if (!(u == '\n' || (u >= 0x20 && u < 0x7F) || (u >= 0x80 && u <= 0x89))) is_text = false;
      }
      if (!is_text) continue;
      std::string out = NameGlyphs(text, text.size());
      if (out.empty()) { std::fprintf(stderr, "prompts: no room in a text at %08zX\n", at + s); continue; }
      if (out == text) continue;
      out.resize(text.size(), '\0');
      g_prompt_originals.push_back({at + uint32_t(s), text});
      if (wr(at + uint32_t(s), out.data(), out.size()) == out.size()) ++glyph_texts;
    }
    std::fprintf(stderr, "prompts: button symbols named in %d texts (%s)\n", glyph_texts,
                 XboxPrompts() ? "Xbox" : "PlayStation");
  }
}

// The menu's "Button prompts" or a binding changed: the game's own texts back, rewritten again from the next try.
void PromptsChanged() {
  auto wr = reinterpret_cast<WriteFn>(lr::CoreProc("llama_vita_write"));
  int n = 0;
  for (auto& [addr, bytes] : g_prompt_originals)
    if (wr && wr(addr, bytes.data(), bytes.size()) == bytes.size()) ++n;
  std::fprintf(stderr, "prompts: %d of %zu texts put back (%s prompts next)\n", n, g_prompt_originals.size(),
               XboxPrompts() ? "Xbox" : "PlayStation");
  g_prompt_originals.clear();
  ++g_restarts;   // (resets PatchPrompts' state)
  g_patch_now = true;
}

// The player's name for TxK's high scores. The game takes it from the PSN ID (sceNpManagerGetNpId) when it starts,
// only while "online" (VITA3K_NP_ONLINE, SyncBoards) - else its tables say "last-logged". The core renames its account
// (our branch: llama_vita_set_user_name; kept until the account starts, then saved). No name: nothing to set.
bool SetPlayerName() {
  using SetNameFn = int (*)(const char*);
  auto set = reinterpret_cast<SetNameFn>(lr::CoreProc("llama_vita_set_user_name"));
  const std::string name = settings::Str("player_name", txk_menu::kDefaultPlayerName);
  if (name.empty()) { std::fprintf(stderr, "player name: none (offline: the boards say last-logged)\n"); return true; }
  const bool ok = set && set(name.c_str());
  std::fprintf(stderr, "player name: %s%s\n", name.c_str(), ok ? "" : " (the core can't set it)");
  return ok;
}

// TxK's high-score boards in its save, ux0\user\<n>\savedata\<title>\gilesdata.bin: "TXKDATA\0", then Classic, Pure,
// Survival, each "SCOREL0\0", a 20-byte PSN ID, 10 rows of {s32 score, u32 rank, SceNpOnlineId name (16 characters, a
// terminator, 3 spare)}; the game reads them when it starts and writes them after a Game Over.
constexpr size_t kBoardsAt = 8, kBoardSize = 0x134, kRowsAt = 0x1c, kRowSize = 0x1c, kRows = 10;

// The three boards at b (3 * kBoardSize bytes), repaired, and the rows named `from` renamed `to` (from empty: none).
// Repaired: rows whose score can't be real are dropped - before v1.4.1 the core answered TxK's online ranking request
// (sceNpScoreGetRankingByNpId) with a success that wrote nothing, and the game put its uninitialised result buffer into
// the boards: rows such as "10. <name> has no score" (a negative score) or "1. <name> 1006632960". Real scores are
// positive and far below 100 million. The rows left move up and are numbered again. Returns whether b changed.
bool FixBoards(uint8_t* b, const std::string& from, const std::string& to) {
  bool changed = false;
  for (int n = 0; n < 3; ++n) {
    uint8_t* board = b + n * kBoardSize;
    if (std::memcmp(board, "SCOREL0", 8) != 0) continue;
    std::vector<uint8_t> rows(kRows * kRowSize, 0);
    size_t kept = 0;
    for (size_t r = 0; r < kRows; ++r) {
      uint8_t* row = board + kRowsAt + r * kRowSize;
      int32_t score;
      std::memcpy(&score, row, 4);
      const std::string name(reinterpret_cast<const char*>(row + 8), strnlen(reinterpret_cast<const char*>(row + 8), 16));
      if (name.empty() || score < 0 || score >= 100000000) continue;
      uint8_t* out = rows.data() + kept * kRowSize;
      std::memcpy(out, row, kRowSize);
      const uint32_t rank = uint32_t(++kept);
      std::memcpy(out + 4, &rank, 4);
      if (!from.empty() && name == from) {
        std::memset(out + 8, 0, 17);
        std::memcpy(out + 8, to.data(), std::min<size_t>(to.size(), 16));
      }
    }
    if (std::memcmp(board + kRowsAt, rows.data(), rows.size()) != 0) {
      std::memcpy(board + kRowsAt, rows.data(), rows.size());
      changed = true;
    }
  }
  return changed;
}

// Before the game (re)starts, the boards in the save: repaired (FixBoards), and when the name changed since they were
// last given one (setting high_score_name; "Player", v1.4.0's default, when missing), the player's rows renamed - the
// game itself renames only "last-logged" rows, so a score made under an earlier name kept it. A first change keeps
// the save as it was in userdata\txk_scores_backup\. Also "online" (VITA3K_NP_ONLINE, read by the core when the game
// asks) only with a name.
void SyncBoards(const fs::path& udir) {
  const std::string name = settings::Str("player_name", txk_menu::kDefaultPlayerName);
  const std::string boards_name = settings::Str("high_score_name", "Player");
  const bool rename = !name.empty() && name != boards_name;
  std::error_code ec;
  for (const auto& user : fs::directory_iterator(udir / "vita3k" / "ux0" / "user", ec)) {
    std::error_code ec2;
    for (const auto& title : fs::directory_iterator(user.path() / "savedata", ec2)) {
      const fs::path save = title.path() / "gilesdata.bin";
      std::ifstream in(save, std::ios::binary);
      if (!in) continue;
      std::vector<uint8_t> d((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
      in.close();
      if (d.size() < kBoardsAt + 3 * kBoardSize || std::memcmp(d.data(), "TXKDATA", 8) != 0) continue;
      if (!FixBoards(d.data() + kBoardsAt, rename ? boards_name : "", name)) continue;
      const fs::path backup = udir / "txk_scores_backup" / (user.path().filename().string() + "_" +
                                                            title.path().filename().string() + "_gilesdata.bin");
      if (!fs::exists(backup)) {
        fs::create_directories(backup.parent_path(), ec2);
        fs::copy_file(save, backup, ec2);
      }
      const fs::path tmp = save.string() + ".new";
      {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(d.data()), std::streamsize(d.size()));
        if (!out) { std::fprintf(stderr, "high scores: can't write %s\n", tmp.string().c_str()); continue; }
      }
      fs::rename(tmp, save, ec2);
      std::fprintf(stderr, "high scores: %s %s%s\n", ec2 ? "could not update" : "updated", save.string().c_str(),
                   rename ? (" (\"" + boards_name + "\" -> \"" + name + "\")").c_str() : "");
    }
  }
  if (rename) settings::Save("high_score_name", name);
  SetEnvironmentVariableA("VITA3K_NP_ONLINE", name.empty() ? "0" : "1");
}

bool DumpGuest(const std::string& path) {
  auto rd = reinterpret_cast<ReadFn>(lr::CoreProc("llama_vita_read"));
  auto next = reinterpret_cast<RangeFn>(lr::CoreProc("llama_vita_next_range"));
  if (!rd || !next) { std::fprintf(stderr, "memdump: the core has no llama_vita_read\n"); return false; }
  FILE* o = std::fopen(path.c_str(), "wb");
  if (!o) return false;
  std::fwrite("VMEM", 1, 4, o);
  std::vector<uint8_t> buf;
  uint64_t total = 0;
  int ranges = 0;
  for (uint32_t at = 0x1000, len = 0;; at += len) {
    const uint32_t start = next(at, &len);
    if (!start) break;
    at = start;
    if (start >= 0x60000000u && start < 0x7F000000u) continue;   // GPU memory (Vita3K's 0x6..., 0x7...): no game state
    buf.resize(len);
    rd(start, buf.data(), len);
    std::fwrite(&start, 4, 1, o);
    std::fwrite(&len, 4, 1, o);
    std::fwrite(buf.data(), 1, len, o);
    total += len;
    ++ranges;
    if (uint64_t(start) + len >= 0x100000000ull) break;
  }
  std::fclose(o);
  std::fprintf(stderr, "memdump %s: %d ranges, %.1f MB\n", path.c_str(), ranges, total / 1048576.0);
  return true;
}

int BtnByName(const std::string& n) {
  static const char* names[] = {"b", "y", "select", "start", "up", "down", "left", "right",
                                "a", "x", "l", "r", "l2", "r2", "l3", "r3"};
  for (int i = 0; i < 16; ++i)
    if (n == names[i]) return i;
  return -1;
}

bool WriteBmp(const std::string& path, const lr::Frame& f) {
  if (f.width == 0) return false;
  std::ofstream o(path, std::ios::binary);
  if (!o) return false;
  uint32_t w = f.width, h = f.height, size = 54 + w * h * 4;
  uint8_t hdr[54] = {'B', 'M'};
  auto put32 = [&](int at, uint32_t v) { std::memcpy(hdr + at, &v, 4); };
  put32(2, size); put32(10, 54); put32(14, 40); put32(18, w); put32(22, uint32_t(-int32_t(h)));
  hdr[26] = 1; hdr[28] = 32;
  o.write(reinterpret_cast<char*>(hdr), 54);
  o.write(reinterpret_cast<const char*>(f.pixels.data()), std::streamsize(w) * h * 4);
  return true;
}

bool WriteWav(const std::string& path, const std::vector<int16_t>& s, uint32_t rate) {
  std::ofstream o(path, std::ios::binary);
  if (!o) return false;
  uint32_t data = uint32_t(s.size() * 2), v;
  uint16_t v16;
  o.write("RIFF", 4); v = 36 + data; o.write((char*)&v, 4); o.write("WAVEfmt ", 8);
  v = 16; o.write((char*)&v, 4); v16 = 1; o.write((char*)&v16, 2); v16 = 2; o.write((char*)&v16, 2);
  o.write((char*)&rate, 4); v = rate * 4; o.write((char*)&v, 4); v16 = 4; o.write((char*)&v16, 2);
  v16 = 16; o.write((char*)&v16, 2); o.write("data", 4); o.write((char*)&data, 4);
  o.write(reinterpret_cast<const char*>(s.data()), data);
  return true;
}

// The game: a folder holding eboot.bin and sce_sys\param.sfo (TxK: PCSB00494), else TxK's PSN package (.pkg, any
// region: the core runs it with its licence, vita_pkg.h).
std::string FindGame(const std::string& given) {
  if (!given.empty()) return given;
  const fs::path base(SDL_GetBasePath());
  const std::vector<fs::path> dirs = {base, base / "game", base.parent_path().parent_path()};
  for (const fs::path& d : dirs) {
    std::error_code ec;
    for (auto& e : fs::directory_iterator(d, ec)) {
      if (e.is_directory() && fs::exists(e.path() / "eboot.bin") && fs::exists(e.path() / "sce_sys" / "param.sfo") &&
          e.path().filename().string().rfind("PCS", 0) == 0)
        return e.path().string();
    }
  }
  const fs::path pkg = vitapkg::FindTxK(dirs);
  return pkg.empty() ? std::string() : pkg.string();
}

// The firmware .pup files into system\vita3k\ under the names the core reads them by (hard links: no second copy).
void PlaceFirmware(const fs::path& vita_dir) {
  const fs::path base(SDL_GetBasePath());
  fs::path src;
  for (const fs::path& d : {base / "vita_firmware", base.parent_path().parent_path() / "vita_firmware"})
    if (fs::exists(d / "PSVUPDAT.PUP")) { src = d; break; }
  if (src.empty()) return;
  fs::create_directories(vita_dir);
  const std::pair<const char*, const char*> parts[] = {{"PSVUPDAT.PUP", "firmware.pup"}, {"PSP2UPDAT.PUP", "font.pup"}};
  for (auto [from, to] : parts) {
    std::error_code ec;
    if (!fs::exists(src / from) || fs::exists(vita_dir / to)) continue;
    fs::create_hard_link(src / from, vita_dir / to, ec);
    if (ec) fs::copy_file(src / from, vita_dir / to, ec);
    std::fprintf(stderr, "firmware: %s -> %s%s\n", from, (vita_dir / to).string().c_str(), ec ? " (failed)" : "");
  }
}

// Game buttons: the functions bound in the settings menu (txk_menu.cpp), pad and keyboard. Fixed: the d-pad (and the
// sticks, passed as they are), Back = settings menu, Esc.
uint16_t ReadPad(SDL_Gamepad* pad, const bool* keys) {
  uint16_t b = txk_menu::VitaButtons(controls::Held(pad));
  auto set = [&](int bit, bool on) { if (on) b |= uint16_t(1u << bit); };
  if (pad) {
    auto btn = [&](SDL_GamepadButton x) { return SDL_GetGamepadButton(pad, x); };
    set(lr::UP, btn(SDL_GAMEPAD_BUTTON_DPAD_UP));
    set(lr::DOWN, btn(SDL_GAMEPAD_BUTTON_DPAD_DOWN));
    set(lr::LEFT, btn(SDL_GAMEPAD_BUTTON_DPAD_LEFT));
    set(lr::RIGHT, btn(SDL_GAMEPAD_BUTTON_DPAD_RIGHT));
  }
  if (keys) {
    set(lr::UP, controls::DirHeld(controls::kUp));   // (the function keys: controls::Held, bound in the menu)
    set(lr::DOWN, controls::DirHeld(controls::kDown));
    set(lr::LEFT, controls::DirHeld(controls::kLeft));
    set(lr::RIGHT, controls::DirHeld(controls::kRight));
  }
  return b;
}

// --perf: one line per frame.
void LogPerf(FILE* out, int frame, uint64_t t0, uint64_t present_ns) {
  const lr::Perf& p = lr::FramePerf();
  static uint64_t last_hash = 0;
  int fresh = -1;   // unknown: the picture went to the window on the GPU
  if (p.read_back) {
    uint64_t h = 1469598103934665603ull;   // FNV-1a over every 7th pixel
    const auto& px = lr::LastFrame().pixels;
    for (size_t i = 0; i < px.size(); i += 7) h = (h ^ px[i]) * 1099511628211ull;
    fresh = h != last_hash;
    last_hash = h;
  }
  std::fprintf(out, "%d,%.3f,%.3f,%.3f,%.3f,%.3f,%d\n", frame, (SDL_GetTicksNS() - t0) / 1e6, p.run_ns / 1e6,
               p.gpu_wait_ns / 1e6, p.copy_ns / 1e6, present_ns / 1e6, fresh);
}

void ClosePerf(FILE* out) {
  std::fclose(out);
  FILETIME c, e, k, u;
  if (GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u)) {
    auto sec = [](FILETIME t) { return (uint64_t(t.dwHighDateTime) << 32 | t.dwLowDateTime) / 1e7; };
    std::fprintf(stderr, "perf: process CPU time %.1f s user + %.1f s kernel\n", sec(u), sec(k));
  }
}

// ---- spinner / mouse (2026-12-12; owner: "add mouse support to TxK ... vita if we can; the unlocked option like 4k;
// customisable buttons for the mouse; mix mouse and pad"). As the PC beta's helper (src\txkpc): relative mouse X turns
// the claw, 64 counts a lane at 1x (mouse = 0 .. 5, 0 = off; mouse_reverse), at up to mouse_speed lanes a second
// (0 = unlocked, the default (owner): all at once, no 3-lane cap); the buttons press Vita buttons or touch the screen (txk_menu
// MouseAction), with the pad's. The emulated game can't be patched (the core's JIT), so the host moves the claw in
// guest memory after each frame (eboot traced 2026-12-12, claw update 0x8102b8f8): game object G = 0x810E4890 (a
// fixed global), claw = [G+0x1fc0] (0x810E6850), [claw+0x18] = G; position in lanes = double claw+0x20, from 0.25
// (lane = int(pos - 0.25)); state claw+0xfc (0 / 1 on the web); lanes = [[G+0x208c]] (the level record); closed =
// [G+0x208c]+0xc0 & G+0x2f73 (wraps at lanes: 0.25 .. lanes + 0.25); an open web ends at float G+0x2f9c - 0.5.
// Stick right lowers the position (measured, as the PC beta): mouse right does too. G+0x1d38 (a float) advances every
// play frame and stops in the pause: the claw moves only then. The position is written high word first, then low (the
// core's write is a memcpy: an 8-byte store could tear; half-written it is ~1e-5 lane off). The game runs on its own
// threads: a write may meet its update (one tick of its step or ours lost, nothing worse). The Vita then pulls the
// claw to the lane's centre itself, as it does after the stick.
double g_mouse_travel = 0;
float g_mouse_last_tick = -1;
void MouseClaw(double counts, int frames) {
  static auto rd = reinterpret_cast<ReadFn>(lr::CoreProc("llama_vita_read"));
  static auto wr = reinterpret_cast<WriteFn>(lr::CoreProc("llama_vita_write"));
  static const bool log = std::getenv("TXK_MOUSELOG") != nullptr;
  if (!rd || !wr) return;
  const double rate = std::clamp(txk_menu::MouseRate(), 0.0, 5.0);
  auto u32 = [&](uint32_t a) { uint32_t v = 0; rd(a, &v, 4); return v; };
  auto f32 = [&](uint32_t a) { float v = 0; rd(a, &v, 4); return v; };
  constexpr uint32_t kG = 0x810E4890;
  const uint32_t claw = u32(kG + 0x1fc0);
  const float tick = f32(kG + 0x1d38);
  const bool ticking = tick != g_mouse_last_tick;
  g_mouse_last_tick = tick;
  if (log && counts != 0)
    std::fprintf(stderr, "mouse: counts %.0f, claw %08X, state %u, ticking %d\n", counts, claw,
                 claw ? u32(claw + 0xfc) : 0u, int(ticking));
  if (rate <= 0 || !claw || u32(claw + 0x18) != kG || u32(claw + 0xfc) >= 2 || !ticking) {
    g_mouse_travel = 0;   // (menus, the title, pause, warps, death: counts dropped)
    return;
  }
  const uint32_t rec = u32(kG + 0x208c);
  const int lanes = int(u32(rec));
  uint8_t rec_closed = 0, game_closed = 0;
  rd(rec + 0xc0, &rec_closed, 1);
  rd(kG + 0x2f73, &game_closed, 1);
  const bool closed = (rec_closed & game_closed) != 0;
  if (lanes < 2 || lanes > 256) { g_mouse_travel = 0; return; }
  double pos = 0;
  rd(claw + 0x20, &pos, 8);
  const double was = pos;
  const double top = settings::Num("mouse_speed", 0);
  const bool reverse = settings::Num("mouse_reverse", 0) != 0;
  g_mouse_travel -= counts / 64.0 * rate * (reverse ? -1.0 : 1.0);   // (right = lower, as the stick)
  double add;
  if (top > 0) {
    g_mouse_travel = std::clamp(g_mouse_travel, -3.0, 3.0);
    const double most = top / 60.0 * std::max(1, frames);
    add = std::clamp(g_mouse_travel, -most, most);
  } else {
    add = g_mouse_travel;
  }
  if (add != 0) {
    double p = pos + add;
    if (closed) {
      g_mouse_travel -= add;
      while (p < 0.25) p += lanes;
      while (p >= lanes + 0.25) p -= lanes;
    } else {
      const double end = double(f32(kG + 0x2f9c)) - 0.5;
      const double q = std::clamp(p, 0.25, std::max(0.25, end));
      if (q != p) g_mouse_travel = 0; else g_mouse_travel -= add;
      p = q;
    }
    uint32_t w[2];
    std::memcpy(w, &p, 8);
    wr(claw + 0x24, &w[1], 4);   // high word first
    wr(claw + 0x20, &w[0], 4);
    pos = p;
  }
  if (log && (counts != 0 || add != 0))
    std::fprintf(stderr, "mouse: claw %.4f -> %.4f, counts %.0f, add %.4f, travel %.4f, %s web of %d\n", was, pos, counts,
                 add, g_mouse_travel, closed ? "closed" : "open", lanes);
}

}  // namespace

int main(int argc, char** argv) {
  std::string game, wav, userdata, winshot_file, perf_file;
  bool headless = false, from_launcher = false;
  int frames = -1, menu_test = 0, winshot_at = -1;
  struct SetOpt { int frame; std::string key, value; };
  std::vector<SetOpt> setopts;
  std::vector<int> resets;
  std::vector<Shot> shots;
  std::vector<Press> presses;
  std::vector<StickHold> sticks, touches;   // touches: x, y from 0 to 1 on the picture
  std::vector<MouseMove> mouse_moves;
  std::vector<Press> mouse_presses;   // (btn = mouse button 1 .. 5)
  std::vector<MemDump> memdumps;
  std::vector<Poke> pokes;
  std::vector<MemSeq> memseqs;
  std::vector<PeekLog> peeks;
  std::vector<std::pair<std::string, std::string>> opts;
  for (int i = 1; i < argc; ++i) {
    std::string a = argv[i];
    auto val = [&](const char* p) { return a.substr(std::strlen(p)); };
    if (a == "--headless") headless = true;
    else if (a == "--from-launcher") from_launcher = true;
    else if (a == "--menu" || a == "--menu=all") menu_test = a == "--menu" ? 1 : 2;
    else if (a.rfind("--winshot=", 0) == 0) {
      const std::string v = val("--winshot=");
      winshot_at = std::atoi(v.substr(0, v.find(':')).c_str());
      winshot_file = v.substr(v.find(':') + 1);
    } else if (a.rfind("--reset=", 0) == 0) resets.push_back(std::atoi(val("--reset=").c_str()));
    else if (a.rfind("--setopt=", 0) == 0) {
      const std::string v = val("--setopt=");
      const size_t c = v.find(':'), eq = v.find('=', c);
      if (c != std::string::npos && eq != std::string::npos)
        setopts.push_back({std::atoi(v.substr(0, c).c_str()), v.substr(c + 1, eq - c - 1), v.substr(eq + 1)});
    }
    else if (a.rfind("--perf=", 0) == 0) perf_file = val("--perf=");
    else if (a.rfind("--frames=", 0) == 0) frames = std::atoi(val("--frames=").c_str());
    else if (a.rfind("--wav=", 0) == 0) wav = val("--wav=");
    else if (a.rfind("--userdata=", 0) == 0) userdata = val("--userdata=");
    else if (a.rfind("--opt=", 0) == 0) {
      const std::string v = val("--opt=");
      const size_t eq = v.find('=');
      if (eq != std::string::npos) opts.push_back({v.substr(0, eq), v.substr(eq + 1)});
    } else if (a.rfind("--shot=", 0) == 0) {
      auto v = val("--shot=");
      shots.push_back({std::atoi(v.substr(0, v.find(':')).c_str()), v.substr(v.find(':') + 1)});
    } else if (a.rfind("--poke=", 0) == 0) {
      const std::string v = val("--poke=");
      const size_t c1 = v.find(':'), c2 = v.find(':', c1 + 1);
      Poke pk{std::atoi(v.substr(0, c1).c_str()), uint32_t(std::stoul(v.substr(c1 + 1, c2 - c1 - 1), nullptr, 16)), {}};
      for (size_t i = c2 + 1; i + 1 < v.size(); i += 2) pk.bytes.push_back(uint8_t(std::stoul(v.substr(i, 2), nullptr, 16)));
      pokes.push_back(std::move(pk));
    } else if (a.rfind("--memdump=", 0) == 0) {
      auto v = val("--memdump=");
      memdumps.push_back({std::atoi(v.substr(0, v.find(':')).c_str()), v.substr(v.find(':') + 1)});
    } else if (a.rfind("--memseq=", 0) == 0) {
      MemSeq m{};
      char dir[512] = {};
      if (std::sscanf(val("--memseq=").c_str(), "%d:%d:%511[^:]:%x:%x", &m.f0, &m.f1, dir, &m.start, &m.len) == 5) {
        m.dir = dir;
        memseqs.push_back(m);
      }
    } else if (a.rfind("--peek=", 0) == 0) {
      auto v = val("--peek=");
      PeekLog p;
      const size_t c1 = v.find(':'), c2 = v.find(':', c1 + 1), c3 = v.rfind(':');
      p.f0 = std::atoi(v.substr(0, c1).c_str());
      p.f1 = std::atoi(v.substr(c1 + 1, c2 - c1 - 1).c_str());
      p.path = v.substr(c2 + 1, c3 - c2 - 1);
      for (size_t at = c3 + 1; at < v.size();) {
        size_t e = v.find(',', at);
        if (e == std::string::npos) e = v.size();
        const std::string item = v.substr(at, e - at);
        const size_t gt = item.find('>');
        const uint32_t ad = uint32_t(std::strtoul(item.substr(0, gt).c_str(), nullptr, 16));
        if (gt == std::string::npos) {
          p.addrs.push_back({ad, 0, false});
        } else {   // addr>off or addr>off0-off1 (every word from off0 to off1 inclusive)
          const std::string offs = item.substr(gt + 1);
          const size_t dash = offs.find('-');
          const uint32_t o0 = uint32_t(std::strtoul(offs.substr(0, dash).c_str(), nullptr, 16));
          const uint32_t o1 = dash == std::string::npos ? o0 : uint32_t(std::strtoul(offs.substr(dash + 1).c_str(), nullptr, 16));
          for (uint32_t o = o0; o <= o1; o += 4) p.addrs.push_back({ad, o, true});
        }
        at = e + 1;
      }
      peeks.push_back(p);
    } else if (a.rfind("--stick=", 0) == 0) {
      StickHold h{0, 0.f, 0.f, 6};
      std::sscanf(val("--stick=").c_str(), "%d:%f,%f:%d", &h.frame, &h.x, &h.y, &h.len);
      sticks.push_back(h);
    } else if (a.rfind("--mouse=", 0) == 0) {
      MouseMove mm{0, 0.f, 1};
      std::sscanf(val("--mouse=").c_str(), "%d:%f:%d", &mm.frame, &mm.dx, &mm.len);
      mouse_moves.push_back(mm);
    } else if (a.rfind("--mbutton=", 0) == 0) {
      Press pr{0, 1, 6};
      std::sscanf(val("--mbutton=").c_str(), "%d:%d:%d", &pr.frame, &pr.btn, &pr.len);
      mouse_presses.push_back(pr);
    } else if (a.rfind("--touch=", 0) == 0) {
      StickHold h{0, 0.5f, 0.5f, 6};
      std::sscanf(val("--touch=").c_str(), "%d:%f,%f:%d", &h.frame, &h.x, &h.y, &h.len);
      touches.push_back(h);
    } else if (a.rfind("--press=", 0) == 0) {
      auto v = val("--press=");
      auto c1 = v.find(':'), c2 = v.find(':', c1 + 1);
      int btn = BtnByName(v.substr(c1 + 1, c2 == std::string::npos ? std::string::npos : c2 - c1 - 1));
      if (btn < 0) { std::fprintf(stderr, "unknown button in %s\n", a.c_str()); return 1; }
      presses.push_back({std::atoi(v.substr(0, c1).c_str()), btn,
                         c2 == std::string::npos ? 6 : std::atoi(v.substr(c2 + 1).c_str())});
    } else if (a.rfind("--", 0) == 0) { std::fprintf(stderr, "unknown option %s\n", a.c_str()); return 1; }
    else game = a;
  }
  if (!game.empty()) game = fs::absolute(game).string();
  if (!wav.empty()) wav = fs::absolute(wav).string();
  for (auto& s : shots) s.path = fs::absolute(s.path).string();
  if (!winshot_file.empty()) winshot_file = fs::absolute(winshot_file).string();

  // Touches stay touches (the touchscreen below reads fingers): not also mouse clicks, which the spinner / mouse's
  // buttons would take as theirs.
  SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
  if (!SDL_Init(SDL_INIT_VIDEO | (headless ? 0 : SDL_INIT_AUDIO | SDL_INIT_GAMEPAD))) {
    std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
    return 1;
  }
  const fs::path base(SDL_GetBasePath());
  const fs::path udir = userdata.empty() ? base / "userdata" : fs::absolute(userdata);
  fs::create_directories(udir);
  if (from_launcher) runlog::Start(udir, "txk");   // no console: userdata\logs\txk.log
  settings::SetDefaultText(kDefaults);
  settings::Load((udir / "txk_settings.txt").string());
  volume::Init(udir, "txk");
  txk_menu::Install(from_launcher);
  game = FindGame(game);
  if (game.empty()) {
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "TxK", "Put your TxK game folder (e.g. PCSB00494) or its .pkg in the game folder next to the program.",
                             nullptr);
    return 1;
  }
  const fs::path system_dir = base / "system";
  PlaceFirmware(system_dir / "vita3k");
  if (vitapkg::LowerExt(game) == ".pkg") {   // a PSN package: the core needs its licence beside it (or installed)
    vitapkg::Info info;
    const bool known = vitapkg::ReadInfo(game, &info);
    const fs::path lic = known ? vitapkg::FindLicence(game, info, system_dir / "vita3k", true) : fs::path{};
    std::fprintf(stderr, "game: package %s (%s), licence %s\n", fs::path(game).filename().string().c_str(),
                 info.content_id.c_str(), lic.empty() ? "NOT FOUND" : lic.string().c_str());
    if (lic.empty()) {
      const std::string msg = "TxK's package needs its licence (zRIF). Put the zRIF text in a file named\n    " +
                              fs::path(game).stem().string() + ".zrif\nnext to the package (" +
                              fs::path(game).parent_path().string() + "), or its work.bin / .rif licence.";
      std::fprintf(stderr, "%s\n", msg.c_str());
      if (!headless) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "TxK", msg.c_str(), nullptr);
      return 1;
    }
  }
  // Core options: vita3k_* keys from the settings file, then --opt. Signed in to PSN (and "online", below) by
  // default: TxK then asks for the account's name for its high scores (SetPlayerName).
  lr::SetOption("vita3k_psn_signed_in", "enabled");
  lr::SetOption("vita3k_disable_surface_sync", "enabled");   // (the settings file's keys, below, override these)
  lr::SetOption("vita3k_compile_overlay", "disabled");
  {
    std::ifstream f(udir / "txk_settings.txt");
    std::string line;
    while (std::getline(f, line)) {
      line = line.substr(0, line.find('#'));
      auto eq = line.find('=');
      if (eq == std::string::npos) continue;
      std::string k = line.substr(0, eq);
      k.erase(0, k.find_first_not_of(" \t"));
      k.erase(k.find_last_not_of(" \t\r") + 1);
      if (k.rfind("vita3k_", 0) == 0) lr::SetOption(k, settings::Str(k, ""));
    }
  }
  for (auto& [k, v] : opts) lr::SetOption(k, v);
  // (read by the core's sceMsgDialogInit, our branch llamasoft-vita). The process environment, before the DLL loads:
  // the core has its own C runtime, which copies the environment when it starts (_putenv would only reach ours).
  SetEnvironmentVariableA("VITA3K_AUTO_OK_DIALOG", settings::Str("auto_ok_dialog", "").c_str());
  SyncBoards(udir);   // (and VITA3K_NP_ONLINE: our branch's NP service state says ONLINE when signed in)

  std::string err;
  if (!lr::Load((base / "vita3k_libretro.dll").string(), game, system_dir.string(), udir.string(), &err)) {
    std::fprintf(stderr, "load: %s\n", err.c_str());
    if (!headless) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "TxK", err.c_str(), nullptr);
    return 1;
  }
  std::fprintf(stderr, "loaded %s: %.3f fps, %.0f Hz audio\n", game.c_str(), lr::Fps(), lr::SampleRate());
  SetPlayerName();

  auto scripted = [&](int f) {
    uint16_t b = 0;
    for (auto& p : presses)
      if (f >= p.frame && f < p.frame + p.len) b |= uint16_t(1u << p.btn);
    return b;
  };
  auto scripted_dx = [&](int f) {
    double dx = 0;
    for (auto& mm : mouse_moves)
      if (f >= mm.frame && f < mm.frame + mm.len) dx += mm.dx;
    return dx;
  };
  auto scripted_mouse = [&](int f) {   // (bits 1 << (button - 1))
    uint32_t b = 0;
    for (auto& p : mouse_presses)
      if (f >= p.frame && f < p.frame + p.len && p.btn >= 1 && p.btn <= 5) b |= 1u << (p.btn - 1);
    return b;
  };
  // The mouse's buttons as Vita buttons (RetroPad bits); touch: whether one touches the screen.
  auto mouse_vita = [&](uint32_t mb, bool* touch) {
    uint16_t out = 0;
    for (int i = 0; i < txk_menu::kMouseButtons; ++i) {
      if (!(mb >> i & 1)) continue;
      const int act = txk_menu::MouseAction(i);
      if (act == txk_menu::kMouseTouch) *touch = true;
      else if (act != txk_menu::kNone) out |= txk_menu::VitaButton(act);
    }
    return out;
  };
  std::vector<int16_t> wav_samples;
  FILE* perf = nullptr;
  if (!perf_file.empty()) {
    perf = std::fopen(perf_file.c_str(), "w");
    if (perf) std::fprintf(perf, "frame,wall_ms,run_ms,gpu_wait_ms,copy_ms,present_ms,new\n");
    lr::FramePerf().on = perf != nullptr;
  }
  if (headless) {
    if (frames < 0) frames = 1200;
    // Paced to real time: the emulator runs on its own threads (and prepares the title on one), so frames handed out
    // faster than 60 a second would only skip ahead of it.
    const uint64_t t0 = SDL_GetTicksNS();
    const double frame_ns = 1e9 / lr::Fps();
    for (int f = 0; f < frames; ++f) {
      const uint64_t due = t0 + uint64_t(f * frame_ns);
      if (const uint64_t now = SDL_GetTicksNS(); now < due) SDL_DelayPrecise(due - now);
      bool mouse_touch = false;
      lr::SetButtons(scripted(f) | (txk_menu::MouseRate() > 0 ? mouse_vita(scripted_mouse(f), &mouse_touch) : 0));
      float sx = 0, sy = 0;
      for (auto& h : sticks)
        if (f >= h.frame && f < h.frame + h.len) { sx = h.x; sy = h.y; }
      lr::SetSticks(int(sx * 32767), int(sy * 32767), 0, 0);
      {
        bool down = false;
        float tx = 0, ty = 0;
        for (auto& h : touches)
          if (f >= h.frame && f < h.frame + h.len) { down = true; tx = h.x; ty = h.y; }
        if (mouse_touch && !down) { down = true; tx = ty = 0.5f; }
        lr::SetTouch(down, tx, ty);
      }
      for (auto& o : setopts)
        if (o.frame != f) continue;
        else if (o.key == "button_prompts" || o.key.rfind("bind_", 0) == 0) {   // (the menu's)
          settings::Save(o.key, o.value);
          PromptsChanged();
        }
        else lr::SetOption(o.key, o.value);
      for (int r : resets)
        if (r == f) { SyncBoards(udir); lr::Reset(); ++g_restarts; }
      for (auto& pk : pokes)
        if (pk.frame == f)
          if (auto wr = reinterpret_cast<WriteFn>(lr::CoreProc("llama_vita_write")))
            std::fprintf(stderr, "poke %08X: %zu of %zu bytes\n", pk.addr, wr(pk.addr, pk.bytes.data(), pk.bytes.size()),
                         pk.bytes.size());
      lr::RunFrame();
      MouseClaw(scripted_dx(f), 1);
      if (perf) LogPerf(perf, f, t0, 0);
      PatchPrompts(f);
      auto& au = lr::Audio();
      if (!wav.empty()) wav_samples.insert(wav_samples.end(), au.begin(), au.end());
      au.clear();
      for (auto& s : shots)
        if (s.frame == f && !WriteBmp(s.path, lr::LastFrame())) std::fprintf(stderr, "shot %s failed\n", s.path.c_str());
      for (auto& d : memdumps)
        if (d.frame == f) DumpGuest(d.path);
      for (auto& m : memseqs) {
        if (f < m.f0 || f > m.f1) continue;
        auto rd = reinterpret_cast<ReadFn>(lr::CoreProc("llama_vita_read"));
        if (!rd) continue;
        std::vector<uint8_t> buf(m.len);
        rd(m.start, buf.data(), m.len);
        char name[64];
        std::snprintf(name, sizeof name, "/f%05d.bin", f);
        if (FILE* o = std::fopen((m.dir + name).c_str(), "wb")) {
          std::fwrite(buf.data(), 1, buf.size(), o);
          std::fclose(o);
        }
      }
      for (auto& p : peeks) {
        if (f < p.f0 || f > p.f1) continue;
        auto rd = reinterpret_cast<ReadFn>(lr::CoreProc("llama_vita_read"));
        if (!rd) continue;
        if (!p.out) p.out = std::fopen(p.path.c_str(), "w");
        if (!p.out) continue;
        float sx = 0, sy = 0;
        for (auto& h : sticks)
          if (f >= h.frame && f < h.frame + h.len) { sx = h.x; sy = h.y; }
        std::fprintf(p.out, "%d %.3f %.3f", f, sx, sy);
        for (const PeekAddr& pa : p.addrs) {
          uint32_t w = 0, ad = pa.addr;
          if (pa.ptr) {
            uint32_t base = 0;
            rd(pa.addr, &base, 4);
            ad = base + pa.off;
          }
          rd(ad, &w, 4);
          float fl;
          std::memcpy(&fl, &w, 4);
          std::fprintf(p.out, " %08X %g", w, fl);
        }
        std::fprintf(p.out, "\n");
        if (f == p.f1) { std::fclose(p.out); p.out = nullptr; }
      }
      if ((f + 1) % 600 == 0) {
        static uint64_t last_new = 0;
        std::fprintf(stderr, "frame %d: %.1f s, picture %ux%u, %llu new pictures in the last 600 frames\n", f + 1,
                     (SDL_GetTicksNS() - t0) / 1e9, lr::LastFrame().width, lr::LastFrame().height,
                     (unsigned long long)(lr::NewFrames() - last_new));
        last_new = lr::NewFrames();
      }
    }
    if (!wav.empty()) WriteWav(wav, wav_samples, uint32_t(lr::SampleRate()));
    if (perf) ClosePerf(perf);
    lr::Unload();
    SDL_Quit();
    return 0;
  }

  // present = direct: an OpenGL renderer whose context shares the emulator's, so each picture is copied on the GPU
  // into the window's texture (lr::BlitTo) instead of read back and uploaded again. Falls back to copy.
  bool direct = settings::Str("present", "direct") != "copy" && lr::MakeContextCurrent();
  SDL_Window* win = SDL_CreateWindow("TxK", 1440, 816, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY |
                                                         (direct ? SDL_WINDOW_OPENGL : 0));
  SDL_Renderer* ren = nullptr;
  if (win && direct) {
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);   // (the emulator's hidden context is single-buffered)
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 0);     // the game's alpha is not see-through (overlays, compositors)
    SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 1);
    ren = SDL_CreateRenderer(win, "opengl");
    SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 0);
    if (!ren) {
      std::fprintf(stderr, "present: no shared OpenGL renderer (%s), copying instead\n", SDL_GetError());
      direct = false;
    }
  }
  if (win && !ren) ren = SDL_CreateRenderer(win, nullptr);
  if (!ren) { std::fprintf(stderr, "window: %s\n", SDL_GetError()); return 1; }
  lr::SetCpuReadback(!direct);
  std::fprintf(stderr, "present: %s (%s renderer)\n", direct ? "direct" : "copy", SDL_GetRendererName(ren));
  if (settings::Num("fullscreen", 1) != 0) SDL_SetWindowFullscreen(win, true);
  SDL_SetRenderVSync(ren, settings::Num("vsync", 1) != 0 ? 1 : 0);
  SDL_HideCursor();
  SDL_Texture* tex = nullptr;
  SDL_FRect pic{};   // where the picture was last drawn (render output pixels): touches map onto it
  unsigned tw = 0, th = 0;
  bool tex_gpu = false;      // tex is filled on the GPU (present = direct)
  uint64_t blitted = 0;      // lr::NewFrames() at the last BlitTo
  SDL_AudioSpec spec{SDL_AUDIO_S16, 2, int(lr::SampleRate())};
  SDL_AudioStream* audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
  if (audio) SDL_ResumeAudioStreamDevice(audio);
  SDL_Gamepad* pad = nullptr;
  bool running = true;
  const double frame_ns = 1e9 / lr::Fps();
  uint64_t next = SDL_GetTicksNS();
  const uint64_t perf_t0 = next;
  uint64_t last_present_ns = 0;   // the last upload + draw + present (--perf)
  int frame = 0, presents = 0;
  bool prev_back = false;
  uint32_t prev_held = 0;
  auto set_fullscreen = [&](bool on) {
    SDL_SetWindowFullscreen(win, on);
    settings::Save("fullscreen", on ? "1" : "0");
  };
  // Core options the menu changes: handed to the core as they change (some apply when the game restarts).
  auto apply_core_options = [&] {
    for (const char* k : {"vita3k_resolution_multiplier", "vita3k_anisotropic_filtering"}) {
      const std::string v = settings::Str(k, "");
      if (!v.empty()) lr::SetOption(k, v);
    }
  };
  bool mouse_was_on = false, finger_down = false;
  float mouse_dx = 0, finger_x = 0, finger_y = 0;
  int win_w = 1, win_h = 1;
  while (running) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_EVENT_QUIT) running = false;
      else if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_ESCAPE && !menu::IsOpen()) menu::Open();
      else if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_F11)
        set_fullscreen(!(SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN));
      else if (e.type == SDL_EVENT_FINGER_DOWN || e.type == SDL_EVENT_FINGER_MOTION) {
        finger_down = true;
        finger_x = e.tfinger.x;
        finger_y = e.tfinger.y;
        SDL_GetWindowSize(win, &win_w, &win_h);
      } else if (e.type == SDL_EVENT_FINGER_UP || e.type == SDL_EVENT_FINGER_CANCELED) finger_down = false;
      else if (e.type == SDL_EVENT_WINDOW_FOCUS_GAINED) SDL_HideCursor();
      else if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) SDL_ShowCursor();
      else if (menu::HandleEvent(e)) {}   // typing into the menu's name entry
      else pads::HandleEvent(e);   // controllers: every one open, see pads.h
    }
    pad = pads::Current();
    const uint64_t now = SDL_GetTicksNS();
    // Settings menu (Back / Esc): no frames run while it is open (the game waits for its next vblank).
    {
      const bool back = pad && SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_BACK);
      const uint32_t held = controls::Held(pad), pressed = held & ~prev_held;
      prev_held = held;
      if (!menu::IsOpen() && back && !prev_back) menu::Open();
      prev_back = back;
      if (menu::IsOpen()) {
        menu::Nav nav = menu::ReadNav(pad, SDL_GetKeyboardState(nullptr));
        for (int b = 0; b < controls::kButtonCount; ++b)
          if (pressed >> b & 1) { nav.new_button = b; break; }
        const std::string res_before = settings::Str("vita3k_resolution_multiplier", "1");
        const std::string prompts_before = PromptKey();
        switch (menu::Update(nav, now)) {
          case menu::kQuit: running = false; break;
          case menu::kToggleFullscreen: set_fullscreen(!(SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN)); break;
          case txk_menu::kRestart:
            SyncBoards(udir);
            lr::Reset();
            ++g_restarts;   // (the prompts are rewritten again)
            menu::Toast("Restarting the game", now);
            break;
          case txk_menu::kPlayerName:
            menu::Toast(!SetPlayerName() ? "The name could not be set"
                        : settings::Str("player_name", "").empty() ? "Name cleared: restart the game to apply it"
                                                                   : "Name saved: restart the game to use it",
                        now);
            break;
          default: break;
        }
        apply_core_options();
        if (PromptKey() != prompts_before) PromptsChanged();
        if (settings::Str("vita3k_resolution_multiplier", "1") != res_before)
          menu::Toast("Resolution: restart the game to apply", now);
        next = now;   // paused: no catching up afterwards
      }
    }
    int todo = 0;
    if (!menu::IsOpen()) {
      while (now >= next && todo < 4) { next += uint64_t(frame_ns); ++todo; }
      if (now > next + uint64_t(frame_ns * 8)) next = now;
    }
    // Spinner / mouse (MouseClaw): the cursor caught (relative mode) while it is on and the game has the focus; its
    // X gathered across presents and handed to the next frame run; its buttons as the menu's MOUSE choices say.
    const bool mouse_on = txk_menu::MouseRate() > 0 && !menu::IsOpen() &&
                          (SDL_GetWindowFlags(win) & SDL_WINDOW_INPUT_FOCUS) != 0;
    if (mouse_on != mouse_was_on) {
      SDL_SetWindowRelativeMouseMode(win, mouse_on);
      mouse_was_on = mouse_on;
    }
    float rel_x = 0, rel_y = 0;
    const SDL_MouseButtonFlags rel_buttons = SDL_GetRelativeMouseState(&rel_x, &rel_y);
    mouse_dx = mouse_on ? mouse_dx + rel_x : 0;
    bool mouse_touch = false;
    uint16_t mouse_buttons = 0;
    if (mouse_on) {
      uint32_t mb = 0;
      static const SDL_MouseButtonFlags kMasks[5] = {SDL_BUTTON_LMASK, SDL_BUTTON_RMASK, SDL_BUTTON_MMASK,
                                                     SDL_BUTTON_X1MASK, SDL_BUTTON_X2MASK};
      for (int i = 0; i < 5; ++i)
        if (rel_buttons & kMasks[i]) mb |= 1u << i;
      mouse_buttons = mouse_vita(mb | scripted_mouse(int(frame)), &mouse_touch);
    }
    {   // The Vita's touchscreen: a finger on the picture (a touchscreen: the Deck's) - and, with the spinner / mouse
        // off, the left mouse button there (on, a mouse button set to "Touch the screen" taps its centre). TxK: a tap
        // launches the Supertapper (its smart bomb). Not while our menu is open.
      float tx = 0.5f, ty = 0.5f;
      bool down = mouse_touch;
      if (finger_down) {   // (window coordinates 0 .. 1 -> the picture)
        float rx = 0, ry = 0;
        SDL_RenderCoordinatesFromWindow(ren, finger_x * float(win_w), finger_y * float(win_h), &rx, &ry);
        if (pic.w > 0 && pic.h > 0) { down = true; tx = (rx - pic.x) / pic.w; ty = (ry - pic.y) / pic.h; }
      } else if (!mouse_on && txk_menu::MouseRate() <= 0) {
        float mx = 0, my = 0, rx = 0, ry = 0;
        const SDL_MouseButtonFlags mb = SDL_GetMouseState(&mx, &my);
        SDL_RenderCoordinatesFromWindow(ren, mx, my, &rx, &ry);
        if ((mb & SDL_BUTTON_LMASK) && pic.w > 0 && pic.h > 0) { down = true; tx = (rx - pic.x) / pic.w; ty = (ry - pic.y) / pic.h; }
      }
      down = down && !menu::IsOpen();
      lr::SetTouch(down, down ? tx : 0.f, down ? ty : 0.f);
    }
    for (int k = 0; k < todo; ++k) {
      for (auto& pk : pokes)   // (tests: e.g. a level in the level select, for --perf in a window)
        if (pk.frame == frame)
          if (auto wr = reinterpret_cast<WriteFn>(lr::CoreProc("llama_vita_write"))) wr(pk.addr, pk.bytes.data(), pk.bytes.size());
      lr::SetButtons(ReadPad(pad, SDL_GetKeyboardState(nullptr)) | scripted(frame) | mouse_buttons);
      if (pad)
        lr::SetSticks(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX), SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY),
                        SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTX), SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTY));
      lr::RunFrame();
      MouseClaw(k == 0 ? double(mouse_dx) + scripted_dx(int(frame)) : scripted_dx(int(frame)), 1);
      if (k == 0) mouse_dx = 0;
      if (perf) LogPerf(perf, frame, perf_t0, last_present_ns);
      ++frame;
      PatchPrompts(frame);
      auto& au = lr::Audio();
      {   // heartbeat for the log (userdata\logs\txk.log): when a hang began, whether sound came out
        static size_t hb_samples = 0;
        static int hb_peak = 0;
        hb_samples += au.size();
        for (int16_t s : au) hb_peak = std::max(hb_peak, std::abs(int(s)));
        if (frame % 600 == 0) {
          const std::time_t now = std::time(nullptr);
          char when[16] = {};
          std::strftime(when, sizeof when, "%H:%M:%S", std::localtime(&now));
          std::fprintf(stderr, "%s frame %llu: %zu sound samples in the last 600 frames, peak %d\n", when,
                       (unsigned long long)frame, hb_samples, hb_peak);
          hb_samples = 0;
          hb_peak = 0;
        }
      }
      if (audio && !au.empty()) {
        if (SDL_GetAudioStreamQueued(audio) > int(lr::SampleRate()) * 4 / 10) SDL_ClearAudioStream(audio);
        volume::Put(audio, au.data(), au.size());
      }
      au.clear();
      for (auto& s : shots)
        if (s.frame == frame - 1 && lr::ReadBack()) WriteBmp(s.path, lr::LastFrame());
      if (frames >= 0 && frame >= frames) running = false;
    }
    const uint64_t present_t0 = SDL_GetTicksNS();
    const lr::Frame& f = lr::LastFrame();
    const bool gpu = direct && lr::HasGLFrame();
    if (f.width && (gpu || f.pixels.size() >= size_t(f.width) * f.height)) {
      if (!tex || tw != f.width || th != f.height || tex_gpu != gpu) {
        if (tex) SDL_DestroyTexture(tex);
        // (GPU: RGBA8 like the emulator's picture; drawn opaque, its alpha is not the picture's)
        tex = SDL_CreateTexture(ren, gpu ? SDL_PIXELFORMAT_ABGR8888 : SDL_PIXELFORMAT_XRGB8888,
                                gpu ? SDL_TEXTUREACCESS_STATIC : SDL_TEXTUREACCESS_STREAMING, int(f.width), int(f.height));
        if (tex) SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_NONE);
        tw = f.width;
        th = f.height;
        tex_gpu = gpu;
        blitted = 0;
      }
      if (!gpu) SDL_UpdateTexture(tex, nullptr, f.pixels.data(), int(f.width * 4));
      else if (lr::NewFrames() != blitted) {
        blitted = lr::NewFrames();
        lr::BlitTo(unsigned(SDL_GetNumberProperty(SDL_GetTextureProperties(tex),
                                                  SDL_PROP_TEXTURE_OPENGL_TEXTURE_NUMBER, 0)));
      }
      SDL_SetTextureScaleMode(tex, settings::Str("picture_filter", "sharp") == "sharp" ? SDL_SCALEMODE_NEAREST
                                                                                         : SDL_SCALEMODE_LINEAR);
    }
    int ww = 0, wh = 0;
    SDL_GetRenderOutputSize(ren, &ww, &wh);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderClear(ren);
    if (tex) {   // the Vita's 960:544, as big as fits
      float h = float(wh), w = h * 960.f / 544.f;
      if (w > ww) { w = float(ww); h = w * 544.f / 960.f; }
      SDL_FRect dst{(ww - w) / 2, (wh - h) / 2, w, h};
      SDL_RenderTexture(ren, tex, nullptr, &dst);
      pic = dst;
    }
    if (menu::Shown()) menu::Draw(ren, ww, wh);
    menu::DrawToast(ren, ww, wh, SDL_GetTicksNS());
    if (menu_test && presents == 0) menu::Open(menu_test == 2);
    if (winshot_at >= 0 && presents == winshot_at) {
      if (SDL_Surface* sf = SDL_RenderReadPixels(ren, nullptr)) {
        if (!SDL_SaveBMP(sf, winshot_file.c_str())) std::fprintf(stderr, "winshot: %s\n", SDL_GetError());
        SDL_DestroySurface(sf);
      }
      running = false;
    }
    ++presents;
    SDL_RenderPresent(ren);
    last_present_ns = SDL_GetTicksNS() - present_t0;
  }
  if (perf) ClosePerf(perf);
  if (audio) SDL_DestroyAudioStream(audio);
  if (tex) SDL_DestroyTexture(tex);
  lr::Unload();
  SDL_DestroyRenderer(ren);
  SDL_DestroyWindow(win);
  SDL_Quit();
  return 0;
}
