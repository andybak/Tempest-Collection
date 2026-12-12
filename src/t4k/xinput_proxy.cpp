// xinput_proxy.cpp - Tempest 4000 helper (Steam app 688140, by Llamasoft / Atari, 2018): skips the game's start-up
// video-mode dialog and starts at the desktop's current resolution and refresh rate.
//
// Built 32-bit as xinput1_4.dll (for Win10\Tempest4000.exe) and xinput1_3.dll (for Win7-8\Tempest4000.exe), placed
// next to the game's exe. The game imports only XInputGetState (ordinal 2) from XInput; this DLL forwards XInput to
// the real system DLL. At load it points the exe's DialogBoxParamW import at a wrapper: for the "Welcome to Tempest
// 4000" dialog (resource 130) it lets the dialog fill its mode list (WM_INITDIALOG), selects the entry matching the
// desktop mode ("W x H @R Hz"; same size with the nearest rate, else the biggest), and sends the dialog the list's
// selection change and "Start Game" - so the game stores and saves that mode and the dialog closes before it is
// ever shown. Hold Shift while the game starts to get the dialog (e.g. for Configure Keyboard).
// Steam Deck / Proton: needs the launch option  WINEDLLOVERRIDES="xinput1_3,xinput1_4=n,b" %command%
// Log: t4k_autostart.log next to the exe (the modes seen and the one chosen).
// Also: the 16:9 width on narrower screens (PatchWideViews) and spinner / mouse controls (PatchClawStep; settings in
// t4k_helper.txt beside the exe, written by the launcher).
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <cstdint>
#include <cwchar>

extern "C" IMAGE_DOS_HEADER __ImageBase;   // this DLL's own module (linker-provided)

namespace {

HMODULE g_real = nullptr;
DLGPROC g_orig_proc = nullptr;
decltype(&DialogBoxParamW) g_real_dialog = nullptr;
decltype(&CreateWindowExA) g_real_create = nullptr;
FILE* g_log = nullptr;

void Log(const char* fmt, ...) {
  if (!g_log) return;
  va_list ap;
  va_start(ap, fmt);
  std::vfprintf(g_log, fmt, ap);
  va_end(ap);
  std::fflush(g_log);
}

FARPROC Real(const char* name) {
  if (!g_real) {
    // The system DLL of our own name (xinput1_4.dll / xinput1_3.dll), from the system folder (32-bit: SysWOW64).
    wchar_t self[MAX_PATH], sys[MAX_PATH], path[MAX_PATH];
    GetModuleFileNameW(reinterpret_cast<HMODULE>(&__ImageBase), self, MAX_PATH);
    const wchar_t* base = wcsrchr(self, L'\\');
    GetSystemDirectoryW(sys, MAX_PATH);
    swprintf(path, MAX_PATH, L"%s%s", sys, base ? base : L"\\xinput1_4.dll");
    g_real = LoadLibraryW(path);
  }
  return g_real ? GetProcAddress(g_real, name) : nullptr;
}

struct ListMode { unsigned w, h; int rate; };

// The game's own table behind the list: one DXGI_MODE_DESC (28 bytes: width, height, refresh numerator, denominator,
// format, scanline order, scaling) per list entry, in list order. Found as the one run of records in writable memory
// whose sizes and rates match every list entry (the raw DXGI list elsewhere still has the modes the game dropped).
DWORD* FindModeTable(const ListMode* modes, int n) {
  DWORD* found = nullptr;
  int hits = 0;
  MEMORY_BASIC_INFORMATION mi;
  for (auto* a = static_cast<BYTE*>(nullptr); VirtualQuery(a, &mi, sizeof(mi)) == sizeof(mi);
       a = static_cast<BYTE*>(mi.BaseAddress) + mi.RegionSize) {
    if (mi.State != MEM_COMMIT || !(mi.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE)) || (mi.Protect & PAGE_GUARD))
      continue;
    auto* p = static_cast<DWORD*>(mi.BaseAddress);
    const size_t words = mi.RegionSize / 4;
    for (size_t i = 0; i + size_t(n) * 7 <= words; ++i) {
      if (p[i] != modes[0].w || p[i + 1] != modes[0].h) continue;
      bool all = true;
      for (int k = 0; k < n && all; ++k) {
        const DWORD* r = p + i + size_t(k) * 7;
        all = r[0] == modes[k].w && r[1] == modes[k].h && r[3] &&
              std::abs(double(r[2]) / r[3] - modes[k].rate) <= 1.0;
      }
      if (all) { found = p + i; ++hits; }
    }
    if (static_cast<BYTE*>(mi.BaseAddress) + mi.RegionSize < static_cast<BYTE*>(mi.BaseAddress)) break;
  }
  Log("mode table: %d match(es)%s\n", hits, hits == 1 ? "" : " - not changed");
  return hits == 1 ? found : nullptr;
}

// Picks the list entry for the desktop's current mode and starts the game with it. False: nothing suitable.
bool StartWithDesktopMode(HWND dlg) {
  HWND list = GetDlgItem(dlg, 2004);
  const int n = list ? int(SendMessageW(list, LB_GETCOUNT, 0, 0)) : 0;
  DEVMODEW dm{};
  dm.dmSize = sizeof(dm);
  EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &dm);
  int want_w = int(dm.dmPelsWidth), want_h = int(dm.dmPelsHeight), want_r = int(dm.dmDisplayFrequency);
  // Test: T4K_TEST_MODE=1280x800 starts at that size instead of the desktop's (e.g. a Steam Deck's screen in a window).
  if (const char* m = std::getenv("T4K_TEST_MODE")) {
    int w = 0, h = 0;
    if (std::sscanf(m, "%dx%d", &w, &h) == 2 && w > 0 && h > 0) { want_w = w; want_h = h; Log("test mode %dx%d\n", w, h); }
  }
  Log("desktop %dx%d @%d Hz, %d modes in the list\n", want_w, want_h, want_r, n);
  // Score: the desktop's size (exact), else its aspect ratio and the biggest size; then the rate nearest the desktop's.
  int best = -1;
  long long best_score = -1;
  unsigned best_w = 0, best_h = 0;
  static ListMode modes[1024];
  int parsed = 0;
  for (int i = 0; i < n; ++i) {
    wchar_t text[128] = {};
    unsigned w = 0, h = 0;
    int r = 0;
    if (SendMessageW(list, LB_GETTEXTLEN, i, 0) < 127) SendMessageW(list, LB_GETTEXT, i, reinterpret_cast<LPARAM>(text));
    const bool ok = swscanf(text, L"%u x %u @%d", &w, &h, &r) == 3 && w && h;
    if (i < 1024) modes[i] = {w, h, r};
    if (!ok) continue;
    ++parsed;
    const bool same_size = int(w) == want_w && int(h) == want_h;
    const bool same_aspect = want_h && std::abs(double(w) / h - double(want_w) / want_h) < 0.02;
    const long long score = (same_size ? 1LL << 50 : 0) + (same_aspect ? 1LL << 49 : 0) +
                            (long long(w) * h << 10) + (1000 - std::min(1000, std::abs(r - want_r)));
    if (score > best_score) { best_score = score; best = i; best_w = w; best_h = h; }
  }
  if (best < 0) return false;
  wchar_t chosen[128] = {};
  SendMessageW(list, LB_GETTEXT, best, reinterpret_cast<LPARAM>(chosen));
  Log("chosen: %d (%ls)\n", best, chosen);
  SendMessageW(list, LB_SETCURSEL, best, 0);
  g_orig_proc(dlg, WM_COMMAND, MAKEWPARAM(2004, LBN_SELCHANGE), reinterpret_cast<LPARAM>(list));

  // The game keeps only its first 256 DXGI modes, which on a big, fast monitor cuts the desktop's own mode off the
  // list. Then the chosen entry of the game's table becomes the desktop mode before Start Game copies it (the game
  // sizes both its output and its picture from it, and sets "the closest match" of it).
  if ((int(best_w) != want_w || int(best_h) != want_h) && parsed == n && n <= 1024) {
    if (DWORD* table = FindModeTable(modes, n)) {
      DWORD* r = table + size_t(best) * 7;
      Log("table entry %d: %lux%lu @%lu/%lu -> %dx%d @%d/1\n", best, r[0], r[1], r[2], r[3], want_w, want_h, want_r);
      r[0] = DWORD(want_w);
      r[1] = DWORD(want_h);
      r[2] = DWORD(want_r);
      r[3] = 1;
    }
  }
  g_orig_proc(dlg, WM_COMMAND, MAKEWPARAM(IDOK, BN_CLICKED), reinterpret_cast<LPARAM>(GetDlgItem(dlg, IDOK)));
  return true;
}

INT_PTR CALLBACK WrapperProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
  const INT_PTR r = g_orig_proc(dlg, msg, wp, lp);
  if (msg == WM_INITDIALOG) {
    // The list is filled by now: answer it before the dialog is shown (EndDialog during WM_INITDIALOG means it
    // never appears). If it is not filled yet, try once more from the message loop.
    if (!StartWithDesktopMode(dlg)) PostMessageW(dlg, WM_APP + 0x54, 0, 0);
  } else if (msg == WM_APP + 0x54) {
    if (!StartWithDesktopMode(dlg)) Log("no mode to pick: the dialog stays\n");
  }
  return r;
}

INT_PTR WINAPI HookDialogBoxParamW(HINSTANCE inst, LPCWSTR tmpl, HWND parent, DLGPROC proc, LPARAM lp) {
  const bool welcome = IS_INTRESOURCE(tmpl) && LOWORD(reinterpret_cast<ULONG_PTR>(tmpl)) == 130;
  if (!welcome || (GetAsyncKeyState(VK_SHIFT) & 0x8000)) {
    if (welcome) Log("Shift held: the dialog is shown\n");
    return g_real_dialog(inst, tmpl, parent, proc, lp);
  }
  g_orig_proc = proc;
  return g_real_dialog(inst, tmpl, parent, WrapperProc, lp);
}

HWND WINAPI HookCreateWindowExA(DWORD ex, LPCSTR cls, LPCSTR name, DWORD style, int x, int y, int w, int h,
                                HWND parent, HMENU menu, HINSTANCE inst, LPVOID param);

// The Atari video at the start (Assets\\Atari.mp4): the game plays it with MFPlay in its first window, and when
// MFPCreateMediaPlayer fails it goes straight on - destroys that window and makes the game's (the path it takes after
// the video). With skip_intro = 1 it fails on purpose.
using MFPCreate = HRESULT(WINAPI*)(LPCWSTR, BOOL, DWORD, void*, HWND, void**);
MFPCreate g_real_mfp = nullptr;
bool g_skip_intro_setting();
HRESULT WINAPI HookMFPCreateMediaPlayer(LPCWSTR url, BOOL start, DWORD opts, void* cb, HWND w, void** player) {
  if (g_skip_intro_setting()) {
    Log("Atari video skipped\n");
    if (player) *player = nullptr;
    return E_FAIL;
  }
  return g_real_mfp(url, start, opts, cb, w, player);
}

DWORD WINAPI GameGetState(DWORD user, void* state);
void** g_xi_slot = nullptr;   // the game's XInputGetState import
void KeepImport();

// Points the exe's imports of user32!DialogBoxParamW, CreateWindowExA and MFPlay!MFPCreateMediaPlayer at our hooks,
// and its XInputGetState import at GameGetState.
void HookImport() {
  auto* base = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
  auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
  auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
  const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
  int hooked = 0;
  for (auto* imp = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress); imp->Name; ++imp) {
    const char* dll = reinterpret_cast<char*>(base + imp->Name);
    if (_stricmp(dll, "USER32.dll") != 0 && _stricmp(dll, "MFPlay.DLL") != 0) continue;
    auto* names = reinterpret_cast<IMAGE_THUNK_DATA*>(base + (imp->OriginalFirstThunk ? imp->OriginalFirstThunk
                                                                                       : imp->FirstThunk));
    auto* slots = reinterpret_cast<IMAGE_THUNK_DATA*>(base + imp->FirstThunk);
    for (; names->u1.AddressOfData; ++names, ++slots) {
      if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
      auto* by_name = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData);
      const char* fn = reinterpret_cast<char*>(by_name->Name);
      ULONG_PTR hook = 0;
      if (std::strcmp(fn, "DialogBoxParamW") == 0) {
        g_real_dialog = reinterpret_cast<decltype(&DialogBoxParamW)>(slots->u1.Function);
        hook = reinterpret_cast<ULONG_PTR>(&HookDialogBoxParamW);
      } else if (std::strcmp(fn, "MFPCreateMediaPlayer") == 0) {
        g_real_mfp = reinterpret_cast<MFPCreate>(slots->u1.Function);
        hook = reinterpret_cast<ULONG_PTR>(&HookMFPCreateMediaPlayer);
      } else if (std::strcmp(fn, "CreateWindowExA") == 0) {
        g_real_create = reinterpret_cast<decltype(&CreateWindowExA)>(slots->u1.Function);
        hook = reinterpret_cast<ULONG_PTR>(&HookCreateWindowExA);
      } else {
        continue;
      }
      DWORD old = 0;
      VirtualProtect(&slots->u1.Function, sizeof(slots->u1.Function), PAGE_READWRITE, &old);
      slots->u1.Function = hook;
      VirtualProtect(&slots->u1.Function, sizeof(slots->u1.Function), old, &old);
      Log("%s hooked\n", fn);
      ++hooked;
    }
  }
  if (hooked < 3) Log("imports: %d of 3 hooked\n", hooked);
  // The game's XInputGetState import (XINPUT1_4 / XINPUT1_3, ordinal 2) -> GameGetState, an internal function, not
  // this DLL's export: Steam's overlay (Steam Input on: a Steam Controller, a Deck, a PlayStation pad ...) diverts the
  // XInputGetState of every XInput DLL in the game to its own pad - ours too - so the mouse buttons never reached the
  // game (owner, 2026-12-12, Steam Controller trackpad: the claw turned, mouse 1 / 2 did nothing; the log had no 13 s
  // "diag:" line, written only from here). As the TxK PC beta's helper (2026-12-04). KeepImport keeps it ours.
  for (auto* imp = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress); imp->Name; ++imp) {
    const char* dll = reinterpret_cast<char*>(base + imp->Name);
    if (_strnicmp(dll, "XINPUT", 6) != 0) continue;
    auto* names = reinterpret_cast<IMAGE_THUNK_DATA*>(base + (imp->OriginalFirstThunk ? imp->OriginalFirstThunk
                                                                                       : imp->FirstThunk));
    auto* slots = reinterpret_cast<IMAGE_THUNK_DATA*>(base + imp->FirstThunk);
    for (; names->u1.AddressOfData; ++names, ++slots) {
      const bool get_state =
          IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)
              ? IMAGE_ORDINAL(names->u1.Ordinal) == 2
              : std::strcmp(reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData)->Name,
                            "XInputGetState") == 0;
      if (!get_state) continue;
      g_xi_slot = reinterpret_cast<void**>(&slots->u1.Function);
      Log("XInputGetState import (%s) -> ours\n", dll);
      KeepImport();
    }
  }
  if (!g_xi_slot) Log("XInputGetState import not found\n");
}

// Puts the game's XInputGetState import back on GameGetState if anything rewrote it (cheap: one compare). Called from
// the game window's procedure and the claw update.
void KeepImport() {
  if (!g_xi_slot || *g_xi_slot == reinterpret_cast<void*>(&GameGetState)) return;
  static int told = 0;
  if (told++ < 3) Log("XInputGetState import was %p: set to ours\n", *g_xi_slot);
  DWORD old;
  if (VirtualProtect(g_xi_slot, sizeof(void*), PAGE_READWRITE, &old)) {
    *g_xi_slot = reinterpret_cast<void*>(&GameGetState);
    VirtualProtect(g_xi_slot, sizeof(void*), old, &old);
  }
}

// ---- Full 16:9 width on narrower screens ("Vert+"; 2026-12-07, a player: the fourth warp gem was cut off on the Deck's
// 16:10 screen; owner: "keeping the width in tempest is key, and adding height is more helpful").
// The game's 3D views keep a fixed vertical field of view (45 degrees: tan(pi/8); one view takes tan(x * pi/4)) and
// divide the width by the screen's aspect, so a screen narrower than 16:9 loses picture at the sides (Hor-). Each view
// setup is: movsd / mulsd xmm0, [angle] ; call tan (the CRT's SSE2 tan: argument and result in xmm0) ; then
// 1 / (aspect * t) and 1 / t into the projection. We point those tan calls at WideTan, which returns
// tan * max(1, (16/9) / aspect): the horizontal scale then equals 16:9's and the extra room goes to the height.
// Found by pattern (the Win10 and Win7-8 exes are different builds): the angle constant is pi/8 or pi/4 and the view
// reads the render width, [object + 0x2b2c] (height + 0x2b30), within 0x80 bytes - 6 views in each exe (a square
// view drawn into a texture has no width read and is left alone). The aspect is the game's own: the object pointer is
// the global the code near those reads loads (mov reg, [global]); checked for a sane size before use.
// Off: T4K_VERT_PLUS=0 in the environment. Only the overlay views use it now (WideTanC: views 4 + 5).
uintptr_t g_screen_globals[16];
int g_screen_global_count = 0;
volatile LONG g_aspect_logged_w = 0, g_aspect_logged_h = 0;

bool ReadScreenSize(int* w, int* h) {
  for (int i = 0; i < g_screen_global_count; ++i) {
    __try {
      const auto obj = *reinterpret_cast<const BYTE* const*>(g_screen_globals[i]);
      if (!obj) continue;
      const int ww = *reinterpret_cast<const int*>(obj + 0x2b2c);
      const int hh = *reinterpret_cast<const int*>(obj + 0x2b30);
      if (ww >= 320 && ww <= 16384 && hh >= 200 && hh <= 16384) { *w = ww; *h = hh; return true; }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
  }
  return false;
}

// Per view (the order found; test: T4K_VIEW_K=k0,k1,... overrides each view's factor, "-" = the normal one) and a
// count of each view's use, logged every 10 s (test: T4K_VIEW_LOG=1), to tell the HUD's view from the play area's.
constexpr int kMaxViews = 8;
double g_view_k[kMaxViews];
volatile LONG g_view_calls[kMaxViews];
bool g_view_log = false;

extern "C" double __cdecl WideTanC(int view, double angle) {
  const double t = std::tan(angle);
  if (view >= 0 && view < kMaxViews) InterlockedIncrement(&g_view_calls[view]);
  {   // (every run, for the first 3 minutes: which views the title / play use; T4K_VIEW_LOG=1: all the time)
    static ULONGLONG next = 0, stop = GetTickCount64() + 180000;
    const ULONGLONG now = GetTickCount64();
    if (now >= next && (g_view_log || now < stop)) {
      next = now + 10000;
      Log("view uses:");
      for (int i = 0; i < kMaxViews; ++i) Log(" %ld", InterlockedExchange(&g_view_calls[i], 0));
      Log("\n");
    }
  }
  int w = 0, h = 0;
  if (!ReadScreenSize(&w, &h)) return t;
  const double aspect = double(w) / double(h);
  // The 16:9 width only for the overlay (views 4 and 5: title logo, text, menus - and, we expect, the HUD with the warp
  // gems); the play area (views 0 - 3) keeps the game's own framing, as big as the game draws it at this height.
  // (Owner 2026-12-07 on the Deck, the 16:9 width on every view: "quite zoomed out ... the HUD should be our key".)
  // Measured on the title at 1280x800: view 0 = the tunnel behind, view 5 = logo + text, view 4 no visible change.
  const bool overlay = view == 4 || view == 5;
  double k = overlay ? std::max(1.0, (16.0 / 9.0) / aspect) : 1.0;
  if (view >= 0 && view < kMaxViews && g_view_k[view] > 0) k = g_view_k[view];
  if (InterlockedExchange(&g_aspect_logged_w, w) != w || InterlockedExchange(&g_aspect_logged_h, h) != h)
    Log("screen %d x %d (aspect %.4f): view height x %.4f\n", w, h, aspect, std::max(1.0, (16.0 / 9.0) / aspect));
  return t * k;
}

// The game's tan convention: the argument in xmm0, the result in xmm0 (clobbers only the usual scratch registers).
// One stub per view, passing its number.
#define WIDE_TAN_STUB(n)                 \
  __declspec(naked) void WideTan##n() {  \
    __asm sub esp, 8                     \
    __asm movsd qword ptr [esp], xmm0    \
    __asm push n                         \
    __asm call WideTanC                  \
    __asm add esp, 4                     \
    __asm fstp qword ptr [esp]           \
    __asm movsd xmm0, qword ptr [esp]    \
    __asm add esp, 8                     \
    __asm ret                            \
  }
WIDE_TAN_STUB(0)
WIDE_TAN_STUB(1)
WIDE_TAN_STUB(2)
WIDE_TAN_STUB(3)
WIDE_TAN_STUB(4)
WIDE_TAN_STUB(5)
WIDE_TAN_STUB(6)
WIDE_TAN_STUB(7)
void (*const kWideTan[kMaxViews])() = {WideTan0, WideTan1, WideTan2, WideTan3, WideTan4, WideTan5, WideTan6, WideTan7};

void PatchWideViews() {
  const char* off = std::getenv("T4K_VERT_PLUS");
  if (off && off[0] == '0') { Log("16:9 width: off (T4K_VERT_PLUS=0)\n"); return; }
  auto* base = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
  auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
  const uintptr_t lo = uintptr_t(base), hi = lo + nt->OptionalHeader.SizeOfImage;
  auto* sec = IMAGE_FIRST_SECTION(nt);
  BYTE* text = nullptr;
  size_t size = 0;
  for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i)
    if (std::memcmp(sec[i].Name, ".text", 6) == 0) { text = base + sec[i].VirtualAddress; size = sec[i].Misc.VirtualSize; }
  if (!text) { Log("16:9 width: no .text section\n"); return; }
  const BYTE kWidth[4] = {0x2c, 0x2b, 0x00, 0x00};   // the displacement of [object + 0x2b2c]
  int patched = 0;
  g_view_log = std::getenv("T4K_VIEW_LOG") != nullptr;
  if (const char* list = std::getenv("T4K_VIEW_K")) {   // (test)
    int i = 0;
    for (const char* q = list; *q && i < kMaxViews; ++i) {
      g_view_k[i] = std::atof(q);   // ("-" reads as 0 = the normal factor)
      q = std::strchr(q, ',');
      if (!q) break;
      ++q;
    }
  }
  for (size_t i = 0; i + 24 < size; ++i) {
    const BYTE* p = text + i;
    if (p[0] != 0xF2 || p[1] != 0x0F || (p[2] != 0x10 && p[2] != 0x59) || p[3] != 0x05) continue;   // movsd/mulsd xmm0,[d]
    uintptr_t d;
    std::memcpy(&d, p + 4, 4);
    if (d < lo || d + 8 > hi) continue;
    double angle;
    std::memcpy(&angle, reinterpret_cast<const void*>(d), 8);
    if (std::fabs(angle - 0.39269908) > 1e-6 && std::fabs(angle - 0.78539816) > 1e-6) continue;   // pi/8, pi/4
    const BYTE* call = nullptr;
    for (int j = 8; j < 24; ++j)
      if (p[j] == 0xE8) { call = p + j; break; }
    if (!call) continue;
    const BYTE* from = std::max<const BYTE*>(text, p - 0x80);
    const BYTE* to = std::min<const BYTE*>(text + size, p + 0x80);
    const BYTE* width = std::search(from, to, kWidth, kWidth + 4);
    if (width == to) continue;
    // The object's global: mov reg, [global] (8B, mod 00 rm 101) or mov eax, [global] (A1) before the site.
    for (const BYTE* q = from; q + 6 <= p; ++q) {
      uintptr_t g = 0;
      if (q[0] == 0x8B && (q[1] & 0xC7) == 0x05) std::memcpy(&g, q + 2, 4);
      else if (q[0] == 0xA1) std::memcpy(&g, q + 1, 4);
      if (g < lo || g + 4 > hi) continue;
      bool known = false;
      for (int k = 0; k < g_screen_global_count; ++k) known |= g_screen_globals[k] == g;
      if (!known && g_screen_global_count < 16) g_screen_globals[g_screen_global_count++] = g;
    }
    if (patched >= kMaxViews) break;
    const int32_t rel = int32_t(reinterpret_cast<uintptr_t>(kWideTan[patched]) - (uintptr_t(call) + 5));
    DWORD old = 0;
    VirtualProtect(const_cast<BYTE*>(call + 1), 4, PAGE_EXECUTE_READWRITE, &old);
    std::memcpy(const_cast<BYTE*>(call + 1), &rel, 4);
    VirtualProtect(const_cast<BYTE*>(call + 1), 4, old, &old);
    FlushInstructionCache(GetCurrentProcess(), call, 5);
    Log("16:9 width: view %d at %08x (angle %.4f) -> wide tan\n", patched, unsigned(uintptr_t(call)), angle);
    ++patched;
  }
  Log("16:9 width: %d views, %d object globals\n", patched, g_screen_global_count);
}

// ---- Test switches (scripted runs; nothing here acts without them).
// T4K_TEST_PAD=T:what[:len],... : a scripted pad on user 0 from T seconds after start, for len seconds (default 0.15).
//   what = a b x y lb rb start back up down left right (buttons / d-pad), lx=V / ly=V (left stick, -1..1),
//   mdx=N (N mouse counts, all at once on the first claw update from T: the spinner), mleft mright mmid (mouse
//   buttons). With a scripted pad the claw position is logged (on mouse moves and every 0.5 s).
//   The game takes a new state only when the packet number changes: ours counts up on every read.
//   Only mouse steps (or "none"): no pad at all, for mouse-only runs.
// T4K_TEST_DUMP=T,T,... : writes the game object ([global] + 0x12000 bytes) to t4k_dump_<T>.bin beside the exe.
//   T4K_TEST_GAME=hex: that global (default 543ec0 = the Win10 build's).
struct TestStep { double t, len; WORD buttons; float lx, ly; int mdx, mbuttons; bool used; };
TestStep g_test_steps[256];
int g_test_count = 0;
bool g_test_pad = false;
bool g_test_has_pad = false;   // (a step that is not the mouse's)
double g_test_dump[64];
bool g_test_dumped[64];
int g_test_dump_count = 0;
uintptr_t g_test_game = 0x543ec0;
ULONGLONG g_start_ms = 0;

double Seconds() { return double(GetTickCount64() - g_start_ms) / 1000.0; }

void ParseTestSwitches() {
  if (const char* s = std::getenv("T4K_TEST_PAD")) {
    g_test_pad = true;   // ("none": no pad at all)
    for (const char* q = s; *q && g_test_count < 256;) {
      TestStep st{std::atof(q), 0.15, 0, 0, 0, 0, 0, false};
      const char* c = std::strchr(q, ':');
      const char* end = std::strchr(q, ',');
      if (!end) end = q + std::strlen(q);
      if (c && c < end) {
        char what[32] = {};
        const char* w = c + 1;
        const char* c2 = static_cast<const char*>(std::memchr(w, ':', size_t(end - w)));
        std::memcpy(what, w, std::min<size_t>(31, size_t((c2 ? c2 : end) - w)));
        if (c2) st.len = std::atof(c2 + 1);
        static const struct { const char* n; WORD b; } kButtons[] = {
            {"up", 0x1}, {"down", 0x2}, {"left", 0x4}, {"right", 0x8}, {"start", 0x10}, {"back", 0x20},
            {"lb", 0x100}, {"rb", 0x200}, {"a", 0x1000}, {"b", 0x2000}, {"x", 0x4000}, {"y", 0x8000}};
        for (const auto& k : kButtons)
          if (std::strcmp(what, k.n) == 0) st.buttons = k.b;
        if (std::strncmp(what, "lx=", 3) == 0) st.lx = float(std::atof(what + 3));
        if (std::strncmp(what, "ly=", 3) == 0) st.ly = float(std::atof(what + 3));
        if (std::strncmp(what, "mdx=", 4) == 0) st.mdx = std::atoi(what + 4);
        if (std::strcmp(what, "mleft") == 0) st.mbuttons = 1;
        if (std::strcmp(what, "mright") == 0) st.mbuttons = 2;
        if (std::strcmp(what, "mmid") == 0) st.mbuttons = 4;
        if (st.buttons || st.lx || st.ly) g_test_has_pad = true;
        g_test_steps[g_test_count++] = st;
      }
      q = *end ? end + 1 : end;
    }
    Log("test pad: %d steps\n", g_test_count);
  }
  if (const char* s = std::getenv("T4K_TEST_DUMP")) {
    for (const char* q = s; *q && g_test_dump_count < 64;) {
      g_test_dump[g_test_dump_count++] = std::atof(q);
      const char* end = std::strchr(q, ',');
      q = end ? end + 1 : q + std::strlen(q);
    }
  }
  if (const char* s = std::getenv("T4K_TEST_GAME")) g_test_game = std::strtoul(s, nullptr, 16);
}

void TestDumps() {
  const double now = Seconds();
  for (int i = 0; i < g_test_dump_count; ++i) {
    if (g_test_dumped[i] || now < g_test_dump[i]) continue;
    g_test_dumped[i] = true;
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (wchar_t* slash = wcsrchr(path, L'\\')) swprintf(slash + 1, 64, L"t4k_dump_%g.bin", g_test_dump[i]);
    static BYTE buf[0x12000];
    uintptr_t obj = 0;
    __try {
      obj = *reinterpret_cast<const uintptr_t*>(uintptr_t(GetModuleHandleW(nullptr)) + g_test_game - 0x400000);
      std::memcpy(buf, reinterpret_cast<const void*>(obj), sizeof(buf));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
      Log("dump %g: game object %08x not readable\n", g_test_dump[i], unsigned(obj));
      continue;
    }
    if (FILE* f = _wfopen(path, L"wb")) {
      std::fwrite(buf, 1, sizeof(buf), f);
      std::fclose(f);
    }
    Log("dump %g: game object %08x at %.2f s\n", g_test_dump[i], unsigned(obj), now);
  }
}

// The scripted pad's state now (XINPUT_STATE layout: packet, buttons, triggers, LX, LY, RX, RY).
void TestPadState(void* state) {
  static DWORD packet = 0;
  auto* p = static_cast<BYTE*>(state);
  std::memset(p, 0, 16);
  const double now = Seconds();
  WORD buttons = 0;
  float lx = 0, ly = 0;
  for (int i = 0; i < g_test_count; ++i) {
    const TestStep& st = g_test_steps[i];
    if (now < st.t || now >= st.t + st.len) continue;
    buttons |= st.buttons;
    if (st.lx) lx = st.lx;
    if (st.ly) ly = st.ly;
  }
  const DWORD pk = ++packet;
  const SHORT sx = SHORT(std::max(-1.0f, std::min(1.0f, lx)) * 32767), sy = SHORT(std::max(-1.0f, std::min(1.0f, ly)) * 32767);
  std::memcpy(p, &pk, 4);
  std::memcpy(p + 4, &buttons, 2);
  std::memcpy(p + 8, &sx, 2);
  std::memcpy(p + 10, &sy, 2);
}

// The scripted mouse now: counts for one claw update, and buttons (1 left, 2 right, 4 middle).
int TestMouseDx() {
  const double now = Seconds();
  int dx = 0;
  for (int i = 0; i < g_test_count; ++i)
    if (g_test_steps[i].mdx && !g_test_steps[i].used && now >= g_test_steps[i].t) {
      dx += g_test_steps[i].mdx;
      g_test_steps[i].used = true;
    }
  return dx;
}
int TestMouseButtons() {
  const double now = Seconds();
  int b = 0;
  for (int i = 0; i < g_test_count; ++i)
    if (now >= g_test_steps[i].t && now < g_test_steps[i].t + g_test_steps[i].len) b |= g_test_steps[i].mbuttons;
  return b;
}

// ---- Spinner / mouse (2026-12-09; owner: "add mouse/spinner to T4K's helper"). USB spinners are mice. As T2K / T81:
// relative mouse X, 64 counts a lane at 1x (setting "mouse" in t4k_helper.txt beside the exe, written by the launcher;
// 0 = off; "mouse_reverse" = 1 the other way), mouse left = fire (A), middle = Superzapper (B), right = jump (RT).
// The game has no mouse of its own. Its claw (object esi in the claw update, 0x41d8b0 in both builds) keeps a
// position in lanes, a double at [claw + 0x28], and a velocity [claw + 0x40] built from the stick (stick X x
// [game + 0x7388], -1 here: stick right lowers the position); each update adds velocity x frame step to the position,
// then wraps it on a closed web or stops it at an open web's ends ([game + 0x7384] - 1). We add the mouse's lanes to
// that step (cvtps2pd xmm1,xmm0 / addsd xmm1,[esi+0x28] / movsd [esi+0x28],xmm1 -> a jump to ClawStub), so the game's
// own wrap / stop code takes it from there. Mouse counts go into travel still to do (capped at 3 lanes), spent at up to
// "mouse_top_speed" lanes a second (45 = 0.75 lanes a 60 Hz frame; [game + 0x24] = the frame step in 60ths;
// 0 = uncapped: all of it at once, no 3-lane cap), stopped at an open web's ends (the rest dropped, so turning back
// answers at once); counts from menus / pause (no claw update for 0.15 s) are dropped.
// Mouse input: raw input on the game's window (CreateWindowExA hooked, the window subclassed for WM_INPUT).
constexpr int kGameStep = 0x24, kGameWeb = 0x6474, kGameWebEnds = 0x7384, kGameClosed = 0x735b;
constexpr int kWebClosedMask = 0xc0, kClawGame = 0x20, kClawPos = 0x28;
int g_stick_factor_off = 0x7388;   // (read from the code)
double g_mouse_rate = 1.0;         // lanes per 64 counts; 0 = off
bool g_mouse_reverse = false;
double g_mouse_top_speed = 0;   // lanes a second; 0 = uncapped (the default; no t4k_helper.txt too)
// What each mouse button does (left, right, middle, side "back" X1, side "forward" X2): t4k_helper.txt
// mouse_left = fire / jump / zap / pause / menu / none (launcher CONTROLS), defaults left fire, right jump, middle zap.
enum MouseAction { kNone, kFire, kJump, kZap, kPause, kMenu };
const char* const kActionNames[] = {"none", "fire", "jump", "zap", "pause", "menu"};
const char* const kButtonKeys[] = {"mouse_left", "mouse_right", "mouse_middle", "mouse_x1", "mouse_x2"};
int g_mouse_action[5] = {kFire, kJump, kZap, kNone, kNone};
bool g_skip_intro = false;         // skip_intro = 1: no Atari video at the start
volatile LONG g_mouse_dx = 0;      // counts since the last claw update
volatile LONG g_mouse_buttons = 0; // 1 left, 2 right, 4 middle
bool g_mouse_pressed_once = false; // a mouse button seen: may stand in for a pad
double g_travel = 0;               // lanes still to move
uintptr_t g_claw_return = 0;
double g_claw_add = 0;
HWND g_game_window = nullptr;
LONG g_raw_events = 0;

bool g_skip_intro_setting() { return g_skip_intro; }

void ReadHelperSettings() {
  wchar_t path[MAX_PATH];
  GetModuleFileNameW(nullptr, path, MAX_PATH);
  if (wchar_t* slash = wcsrchr(path, L'\\')) wcscpy(slash + 1, L"t4k_helper.txt");
  if (FILE* f = _wfopen(path, L"r")) {
    char line[256];
    while (std::fgets(line, sizeof(line), f)) {
      char key[64] = {}, text[64] = {};
      if (std::sscanf(line, " %63[a-z0-9_] = %63[a-z0-9.-]", key, text) != 2) continue;
      const double v = std::atof(text);
      for (int b = 0; b < 5; ++b)
        if (std::strcmp(key, kButtonKeys[b]) == 0)
          for (int a = 0; a < 6; ++a)
            if (std::strcmp(text, kActionNames[a]) == 0) g_mouse_action[b] = a;
      if (std::strcmp(key, "skip_intro") == 0) g_skip_intro = v != 0;
      if (std::strcmp(key, "mouse") == 0) g_mouse_rate = std::max(0.0, std::min(5.0, v));
      if (std::strcmp(key, "mouse_reverse") == 0) g_mouse_reverse = v != 0;
      if (std::strcmp(key, "mouse_top_speed") == 0) g_mouse_top_speed = std::max(0.0, std::min(1000.0, v));
    }
    std::fclose(f);
  }
  if (g_mouse_top_speed > 0)
    Log("spinner / mouse: %.2fx%s, top speed %.0f lanes/s\n", g_mouse_rate, g_mouse_reverse ? ", reversed" : "",
        g_mouse_top_speed);
  else
    Log("spinner / mouse: %.2fx%s, uncapped\n", g_mouse_rate, g_mouse_reverse ? ", reversed" : "");
  Log("mouse buttons: left %s, right %s, middle %s, side %s / %s; Atari video %s\n", kActionNames[g_mouse_action[0]],
      kActionNames[g_mouse_action[1]], kActionNames[g_mouse_action[2]], kActionNames[g_mouse_action[3]],
      kActionNames[g_mouse_action[4]], g_skip_intro ? "skipped" : "shown");
}

// The lanes to add to this update's claw step. Runs on the game thread, from ClawStub.
extern "C" double __cdecl ClawMouseC(const BYTE* claw) {
  KeepImport();
  static ULONGLONG last = 0;
  const ULONGLONG now = GetTickCount64();
  LONG dx = InterlockedExchange(&g_mouse_dx, 0);
  if (g_test_pad) dx += TestMouseDx();
  if (now - last > 150) { dx = 0; g_travel = 0; }   // (first update after menus / pause / death)
  last = now;
  if (g_mouse_rate <= 0) return 0;
  double add = 0;
  __try {
    const BYTE* game = *reinterpret_cast<const BYTE* const*>(claw + kClawGame);
    const float factor = *reinterpret_cast<const float*>(game + g_stick_factor_off);
    const float step = *reinterpret_cast<const float*>(game + kGameStep);
    const double sign = (factor < 0 ? -1.0 : 1.0) * (g_mouse_reverse ? -1.0 : 1.0);
    g_travel += double(dx) / 64.0 * g_mouse_rate * sign;
    if (g_mouse_top_speed > 0) {
      g_travel = std::max(-3.0, std::min(3.0, g_travel));
      const double most = g_mouse_top_speed / 60.0 * std::max(0.1, std::min(4.0, double(step)));
      add = std::max(-most, std::min(most, g_travel));
    } else {
      add = g_travel;   // (uncapped)
    }
    const BYTE* web = *reinterpret_cast<const BYTE* const*>(game + kGameWeb);
    const bool closed = (game[kGameClosed] & web[kWebClosedMask]) != 0;
    if (closed) {   // a closed web: wrap round ourselves (the game wraps only while its own velocity points that way,
                    // so with the mouse alone the position went below 0: a negative lane)
      const double pos = *reinterpret_cast<const double*>(claw + kClawPos);
      const double round = double(*reinterpret_cast<const float*>(game + kGameWebEnds)) + 1.0;   // (the game's)
      g_travel -= add;   // (before the wrap: a lap is not travel)
      if (round > 1) {
        if (pos + add < 0) add += round * std::ceil(-(pos + add) / round);
        if (pos + add >= round) add -= round * std::floor((pos + add) / round);
      }
    } else {   // an open web: stop at its ends, and drop what is left
      const double pos = *reinterpret_cast<const double*>(claw + kClawPos);
      const double top = double(*reinterpret_cast<const float*>(game + kGameWebEnds)) - 1.0;
      if (pos + add < 0) { add = std::min(0.0, -pos); g_travel = add; }
      if (pos + add > top) { add = std::max(0.0, top - pos); g_travel = add; }
      g_travel -= add;
    }
    if (g_test_pad) {
      static double next = 0;
      const double pos = *reinterpret_cast<const double*>(claw + kClawPos);
      if (dx || add != 0 || Seconds() >= next) {
        next = Seconds() + 0.5;
        Log("%.2f s: claw %.4f, mouse %ld, add %.4f, travel left %.4f, %s web, step %.3f\n", Seconds(), pos, dx, add,
            g_travel, closed ? "closed" : "open", double(step));
      }
    }
  } __except (EXCEPTION_EXECUTE_HANDLER) {
    add = 0;
    g_travel = 0;
  }
  return add;
}

// In place of the claw update's "cvtps2pd xmm1, xmm0 / addsd xmm1, [esi+0x28] / movsd [esi+0x28], xmm1": the same,
// plus ClawMouseC's lanes. Keeps every general and xmm register (the game's code around it holds values in them).
__declspec(naked) void ClawStub() {
  __asm {
    cvtps2pd xmm1, xmm0
    pushad
    sub esp, 128
    movdqu xmmword ptr [esp], xmm0
    movdqu xmmword ptr [esp + 16], xmm1
    movdqu xmmword ptr [esp + 32], xmm2
    movdqu xmmword ptr [esp + 48], xmm3
    movdqu xmmword ptr [esp + 64], xmm4
    movdqu xmmword ptr [esp + 80], xmm5
    movdqu xmmword ptr [esp + 96], xmm6
    movdqu xmmword ptr [esp + 112], xmm7
    push esi
    call ClawMouseC
    add esp, 4
    fstp qword ptr [g_claw_add]
    movdqu xmm0, xmmword ptr [esp]
    movdqu xmm1, xmmword ptr [esp + 16]
    movdqu xmm2, xmmword ptr [esp + 32]
    movdqu xmm3, xmmword ptr [esp + 48]
    movdqu xmm4, xmmword ptr [esp + 64]
    movdqu xmm5, xmmword ptr [esp + 80]
    movdqu xmm6, xmmword ptr [esp + 96]
    movdqu xmm7, xmmword ptr [esp + 112]
    add esp, 128
    popad
    addsd xmm1, qword ptr [g_claw_add]
    addsd xmm1, qword ptr [esi + 0x28]
    movsd qword ptr [esi + 0x28], xmm1
    jmp dword ptr [g_claw_return]
  }
}

// Finds the claw step (one place in each build) and the stick factor's offset; patches the step to ClawStub.
void PatchClawStep() {
  if (g_mouse_rate <= 0) { Log("spinner / mouse: off\n"); return; }
  auto* base = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
  auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
  auto* sec = IMAGE_FIRST_SECTION(nt);
  BYTE* text = nullptr;
  size_t size = 0;
  for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i)
    if (std::memcmp(sec[i].Name, ".text", 6) == 0) { text = base + sec[i].VirtualAddress; size = sec[i].Misc.VirtualSize; }
  if (!text) return;
  // cvtps2pd xmm1,xmm0 ; addsd xmm1,[esi+0x28] ; movsd [esi+0x28],xmm1 ; call
  static const BYTE kStep[14] = {0x0F, 0x5A, 0xC8, 0xF2, 0x0F, 0x58, 0x4E, 0x28, 0xF2, 0x0F, 0x11, 0x4E, 0x28, 0xE8};
  BYTE* site = nullptr;
  int sites = 0, factors = 0;
  for (size_t i = 0; i + sizeof(kStep) <= size; ++i) {
    const BYTE* p = text + i;
    if (std::memcmp(p, kStep, sizeof(kStep)) == 0) { site = text + i; ++sites; }
    // movss xmm0,[reg+0x21d0] (the stick X) ; mulss xmm0,[reg+factor]
    if (i + 16 <= size && p[0] == 0xF3 && p[1] == 0x0F && p[2] == 0x10 && (p[3] & 0xC0) == 0x80 &&
        p[4] == 0xD0 && p[5] == 0x21 && p[6] == 0 && p[7] == 0 && p[8] == 0xF3 && p[9] == 0x0F && p[10] == 0x59 &&
        (p[11] & 0xC0) == 0x80) {
      std::memcpy(&g_stick_factor_off, p + 12, 4);
      ++factors;
    }
  }
  if (sites != 1 || factors != 1 || g_stick_factor_off <= 0 || g_stick_factor_off > 0x20000) {
    Log("spinner / mouse: claw step %d found, stick factor %d - not patched\n", sites, factors);
    return;
  }
  g_claw_return = uintptr_t(site + 13);
  BYTE patch[13];
  std::memset(patch, 0x90, sizeof(patch));
  patch[0] = 0xE9;
  const int32_t rel = int32_t(reinterpret_cast<uintptr_t>(&ClawStub) - (uintptr_t(site) + 5));
  std::memcpy(patch + 1, &rel, 4);
  DWORD old = 0;
  VirtualProtect(site, sizeof(patch), PAGE_EXECUTE_READWRITE, &old);
  std::memcpy(site, patch, sizeof(patch));
  VirtualProtect(site, sizeof(patch), old, &old);
  FlushInstructionCache(GetCurrentProcess(), site, sizeof(patch));
  Log("spinner / mouse: claw step at %08x, stick factor [game + %x]\n", unsigned(uintptr_t(site)), g_stick_factor_off);
}

LONG g_proc_msgs = 0;
LRESULT CALLBACK GameWindowProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
  InterlockedIncrement(&g_proc_msgs);
  KeepImport();
  if (msg == WM_INPUT) {
    RAWINPUT ri;
    UINT size = sizeof(ri);
    if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lp), RID_INPUT, &ri, &size, sizeof(RAWINPUTHEADER)) != UINT(-1) &&
        ri.header.dwType == RIM_TYPEMOUSE) {
      const RAWMOUSE& m = ri.data.mouse;
      if (!(m.usFlags & MOUSE_MOVE_ABSOLUTE)) InterlockedExchangeAdd(&g_mouse_dx, m.lLastX);
      const USHORT f = m.usButtonFlags;
      LONG b = g_mouse_buttons;
      if (f & RI_MOUSE_LEFT_BUTTON_DOWN) b |= 1;
      if (f & RI_MOUSE_LEFT_BUTTON_UP) b &= ~1;
      if (f & RI_MOUSE_RIGHT_BUTTON_DOWN) b |= 2;
      if (f & RI_MOUSE_RIGHT_BUTTON_UP) b &= ~2;
      if (f & RI_MOUSE_MIDDLE_BUTTON_DOWN) b |= 4;
      if (f & RI_MOUSE_MIDDLE_BUTTON_UP) b &= ~4;
      if (f & RI_MOUSE_BUTTON_4_DOWN) b |= 8;
      if (f & RI_MOUSE_BUTTON_4_UP) b &= ~8;
      if (f & RI_MOUSE_BUTTON_5_DOWN) b |= 16;
      if (f & RI_MOUSE_BUTTON_5_UP) b &= ~16;
      if (b & ~g_mouse_buttons) g_mouse_pressed_once = true;
      InterlockedExchange(&g_mouse_buttons, b);
      if (++g_raw_events == 1) Log("spinner / mouse: first mouse input\n");
    }
  } else if (msg == WM_ACTIVATE && LOWORD(wp) == WA_INACTIVE) {
    InterlockedExchange(&g_mouse_buttons, 0);   // (a button held while leaving the window would stay down)
  }
  const auto proc = reinterpret_cast<WNDPROC>(GetPropW(w, L"t4k_helper_proc"));
  if (msg == WM_NCDESTROY) {
    RemovePropW(w, L"t4k_helper_proc");
    SetWindowLongPtrW(w, GWLP_WNDPROC, LONG_PTR(proc));
  }
  return proc ? CallWindowProcW(proc, w, msg, wp, lp) : DefWindowProcW(w, msg, wp, lp);
}

HWND WINAPI HookCreateWindowExA(DWORD ex, LPCSTR cls, LPCSTR name, DWORD style, int x, int y, int w, int h,
                                HWND parent, HMENU menu, HINSTANCE inst, LPVOID param) {
  HWND wnd = g_real_create(ex, cls, name, style, x, y, w, h, parent, menu, inst, param);
  // Every top-level window it makes: the game destroys its first window and makes another (2026-12-09: the owner's
  // trackpad did nothing - only the first, soon gone, window had the mouse). Each window keeps its own procedure.
  if (wnd && !parent && !(style & WS_CHILD) && g_mouse_rate > 0) {
    g_game_window = wnd;
    SetPropW(wnd, L"t4k_helper_proc", reinterpret_cast<HANDLE>(GetWindowLongPtrW(wnd, GWLP_WNDPROC)));
    SetWindowLongPtrW(wnd, GWLP_WNDPROC, LONG_PTR(&GameWindowProc));
    RAWINPUTDEVICE rid{0x01, 0x02, 0, wnd};   // generic desktop, mouse; only while the window has the focus
    const BOOL ok = RegisterRawInputDevices(&rid, 1, sizeof(rid));
    Log("spinner / mouse: game window %p, raw mouse %s\n", static_cast<void*>(wnd), ok ? "on" : "refused");
  }
  return wnd;
}

// The mouse's buttons in an XInput state, by their actions: fire = A, jump = right trigger, Superzapper = B,
// pause = LB, menu = X (the game's own pad layout).
void AddMouseButtons(BYTE* p, int mb) {
  WORD buttons;
  std::memcpy(&buttons, p + 4, 2);
  for (int b = 0; b < 5; ++b) {
    if (!(mb & (1 << b))) continue;
    switch (g_mouse_action[b]) {
      case kFire: buttons |= 0x1000; break;
      case kZap: buttons |= 0x2000; break;
      case kMenu: buttons |= 0x4000; break;
      case kPause: buttons |= 0x0100; break;
      case kJump: p[7] = 255; break;
      default: break;
    }
  }
  std::memcpy(p + 4, &buttons, 2);
}

// (T4K_TEST_STEAM_DETOUR=1, tests: our export diverted to the pad without the mouse's buttons, as Steam's overlay
// does with Steam Input on; with the import still on the export - T4K_TEST_OLD_IMPORT=1 - mouse buttons do nothing)
DWORD WINAPI SteamLikeGetState(DWORD user, void* state) {
  static unsigned calls = 0;
  if (++calls == 1) Log("test: the diverted export called\n");
  if (g_test_pad) {
    if (user != 0 || !g_test_has_pad) return ERROR_DEVICE_NOT_CONNECTED;
    TestPadState(state);
    return ERROR_SUCCESS;
  }
  static auto f = reinterpret_cast<DWORD(WINAPI*)(DWORD, void*)>(Real("XInputGetState"));
  return f ? f(user, state) : ERROR_DEVICE_NOT_CONNECTED;
}
void TestSteamDetour(void* exported) {
  BYTE jmp[5] = {0xE9};
  const int32_t rel = int32_t(reinterpret_cast<BYTE*>(&SteamLikeGetState) - (static_cast<BYTE*>(exported) + 5));
  std::memcpy(jmp + 1, &rel, 4);
  DWORD old;
  if (VirtualProtect(exported, 5, PAGE_EXECUTE_READWRITE, &old)) {
    std::memcpy(exported, jmp, 5);
    VirtualProtect(exported, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), exported, 5);
    Log("test: our XInputGetState export diverted (as Steam's overlay)\n");
  }
}

// The game's XInputGetState: the system DLL's (under Steam Input: Steam's virtual pad), plus the mouse's buttons.
DWORD WINAPI GameGetState(DWORD user, void* state) {
  static auto f = reinterpret_cast<DWORD(WINAPI*)(DWORD, void*)>(Real("XInputGetState"));
  if (g_test_dump_count) TestDumps();
  {   // (diagnostic, once 13 s in)
    static bool done = false;
    if (!done && g_game_window && Seconds() > 13) {
      done = true;
      RAWINPUTDEVICE devs[8];
      UINT n = 8;
      const UINT got = GetRegisteredRawInputDevices(devs, &n, sizeof(RAWINPUTDEVICE));
      Log("diag: proc ours %d, msgs %ld, raw events %ld, registered %d", int(GetWindowLongPtrW(g_game_window,
          GWLP_WNDPROC) == LONG_PTR(&GameWindowProc)), g_proc_msgs, g_raw_events, int(got));
      for (UINT i = 0; i < got && i < 8; ++i) Log(" [%x/%x flags %lx target %p]", devs[i].usUsagePage, devs[i].usUsage,
                                                  devs[i].dwFlags, static_cast<void*>(devs[i].hwndTarget));
      Log(", foreground %p focus-thread %lu game-thread %lu\n", static_cast<void*>(GetForegroundWindow()),
          GetWindowThreadProcessId(GetForegroundWindow(), nullptr), GetWindowThreadProcessId(g_game_window, nullptr));
    }
  }
  DWORD r;
  if (g_test_pad) {
    r = ERROR_DEVICE_NOT_CONNECTED;
    if (user == 0 && g_test_has_pad) {
      TestPadState(state);
      r = ERROR_SUCCESS;
    }
  } else {
    r = f ? f(user, state) : ERROR_DEVICE_NOT_CONNECTED;
  }
  // The mouse's buttons go to the pad the game uses (the first one connected); with no pad at all, once a mouse
  // button has been pressed, a pad of only those buttons stands in on user 0. Our own packet number moves whenever
  // what we hand over changes (the game ignores a state with an unchanged number).
  static DWORD connected = 0;
  if (user >= 4 || !state || g_mouse_rate <= 0) return r;
  if (r == ERROR_SUCCESS) connected |= 1u << user; else connected &= ~(1u << user);
  int mb = g_mouse_buttons;
  if (g_test_pad) mb |= TestMouseButtons();
  if (mb) g_mouse_pressed_once = true;
  const bool first = (connected & ((1u << user) - 1)) == 0;
  auto* p = static_cast<BYTE*>(state);
  if (r == ERROR_SUCCESS && first) {
    AddMouseButtons(p, mb);
  } else if (r != ERROR_SUCCESS && user == 0 && connected == 0 && g_mouse_pressed_once) {
    std::memset(p, 0, 16);
    AddMouseButtons(p, mb);
    r = ERROR_SUCCESS;
  } else {
    return r;
  }
  static DWORD last_packet = 0, last_mb = 0, packet = 0;
  DWORD real_packet;
  std::memcpy(&real_packet, p, 4);
  if (real_packet != last_packet || DWORD(mb) != last_mb || packet == 0) ++packet;
  last_packet = real_packet;
  last_mb = DWORD(mb);
  std::memcpy(p, &packet, 4);
  return r;
}

}  // namespace

extern "C" {

// XInput, forwarded to the system DLL (the ordinals of xinput1_4 / xinput1_3: the game imports ordinal 2).
DWORD WINAPI XInputGetState(DWORD user, void* state) { return GameGetState(user, state); }
DWORD WINAPI XInputSetState(DWORD user, void* vib) {
  static auto f = reinterpret_cast<DWORD(WINAPI*)(DWORD, void*)>(Real("XInputSetState"));
  return f ? f(user, vib) : ERROR_DEVICE_NOT_CONNECTED;
}
DWORD WINAPI XInputGetCapabilities(DWORD user, DWORD flags, void* caps) {
  static auto f = reinterpret_cast<DWORD(WINAPI*)(DWORD, DWORD, void*)>(Real("XInputGetCapabilities"));
  return f ? f(user, flags, caps) : ERROR_DEVICE_NOT_CONNECTED;
}
void WINAPI XInputEnable(BOOL enable) {
  static auto f = reinterpret_cast<void(WINAPI*)(BOOL)>(Real("XInputEnable"));
  if (f) f(enable);
}
DWORD WINAPI XInputGetBatteryInformation(DWORD user, BYTE type, void* info) {
  static auto f = reinterpret_cast<DWORD(WINAPI*)(DWORD, BYTE, void*)>(Real("XInputGetBatteryInformation"));
  return f ? f(user, type, info) : ERROR_DEVICE_NOT_CONNECTED;
}
DWORD WINAPI XInputGetKeystroke(DWORD user, DWORD reserved, void* key) {
  static auto f = reinterpret_cast<DWORD(WINAPI*)(DWORD, DWORD, void*)>(Real("XInputGetKeystroke"));
  return f ? f(user, reserved, key) : ERROR_DEVICE_NOT_CONNECTED;
}

}  // extern "C"

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID) {
  if (reason == DLL_PROCESS_ATTACH) {
    DisableThreadLibraryCalls(inst);
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (wchar_t* slash = wcsrchr(path, L'\\')) wcscpy(slash + 1, L"t4k_autostart.log");
    g_log = _wfopen(path, L"w");
    // The game is not DPI aware: with Windows display scaling (e.g. 200% on a 4K screen) it would see a scaled-down
    // screen and window and lay its picture out for that inside the real-size output (a quarter of the screen). Made
    // per-monitor aware before it opens any window, it sees the real pixels. (No scaling on the Deck: no change.)
    // Process-wide first; if that is refused (already set), the main thread (our DllMain runs on it at start-up, and
    // windows take the awareness of the thread that creates them).
    HMODULE u32 = GetModuleHandleW(L"user32.dll");
    using SetCtx = BOOL(WINAPI*)(HANDLE);
    using SetThreadCtx = HANDLE(WINAPI*)(HANDLE);
    const HANDLE kPerMonitorV2 = reinterpret_cast<HANDLE>(-4);
    auto set_process = reinterpret_cast<SetCtx>(GetProcAddress(u32, "SetProcessDpiAwarenessContext"));
    auto set_thread = reinterpret_cast<SetThreadCtx>(GetProcAddress(u32, "SetThreadDpiAwarenessContext"));
    if (set_process && set_process(kPerMonitorV2)) {
      Log("DPI aware: process, per monitor v2\n");
    } else {
      const DWORD err = GetLastError();
      const HANDLE prev = set_thread ? set_thread(kPerMonitorV2) : nullptr;
      Log("DPI aware: process refused (error %lu); main thread %s\n", err, prev ? "set" : "refused too");
      if (!set_process && !set_thread) Log("DPI aware (old Windows): %s\n", SetProcessDPIAware() ? "yes" : "no");
    }
    g_start_ms = GetTickCount64();
    ParseTestSwitches();
    ReadHelperSettings();
    HookImport();
    if (std::getenv("T4K_TEST_STEAM_DETOUR")) {   // (tests: see SteamLikeGetState)
      if (std::getenv("T4K_TEST_OLD_IMPORT") && g_xi_slot) {
        DWORD old;
        VirtualProtect(g_xi_slot, sizeof(void*), PAGE_READWRITE, &old);
        *g_xi_slot = reinterpret_cast<void*>(&XInputGetState);
        VirtualProtect(g_xi_slot, sizeof(void*), old, &old);
        g_xi_slot = nullptr;
        Log("test: XInputGetState import left on the export\n");
      }
      TestSteamDetour(reinterpret_cast<void*>(&XInputGetState));
    }
    PatchWideViews();
    PatchClawStep();
  }
  return TRUE;
}
