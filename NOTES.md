# Tempest Collection - development notes

Moved out of CLAUDE.md on 2026-11-27 (it had grown to 63 KB and loads into every session): the detailed and
dated sections, word for word. CLAUDE.md keeps the rules, layout, build / test and current state; the to-do
list is PLAN.md. Dates are when a note was written; later notes (and the code) win where they differ.

## The project header as it stood (2026-11-27)


Owner's project, started 2026-11-08, same toolchain and spirit as Llamasoft on the ST (C:\LlamatronRecomp; its
REMASTER.md is the recipe for the native renderer). Goal: the best version of each game - sharp high-res
graphics, an unlocked (interpolated) frame rate, Xbox-pad stick controls, QoL. All modes first-class
(the owner plays Tempest 2000 mode).
**Defender 2000 moved out (2026-11-22, owner):** its home is C:\LlamatronRecomp (Llamasoft on the ST: d2k.exe, started
from that launcher; notes in its D2K.md, which has this file's old "Defender 2000 renderer" section and PLAN.md's
"Defender 2000"). Its code, tools, cartridge, art pack, Real-ESRGAN, saves and logs/d2k went with it. The core here
still has the D2K-era hooks (survey, OP skip, GPU memory) - T2K uses some; a core fix may belong in both copies.
**PUBLIC since 2026-11-22**: https://github.com/jedeyesniv-art/Tempest-Collection (origin, branch main; release v1.0.0 =
the -Release zip). Commits use the GitHub no-reply email (history rewritten; pre-rewrite backup:
logs\repo-backup-before-email-rewrite.bundle). Push / new releases only when the owner asks.

**NATIVE T3K (2026-11-25, branch t3k-native, not merged yet):** Travis's contribution (credit him as FROGACUDA; GitHub link from the owner at release) (logs/t3k_native: patch,
HANDOFF.txt, T3K-NATIVE.md; base 47bdc7a, applied cleanly) replaces Nuance in t3k.exe: src/t3k_runtime/game/ = T3K's
own MPE code reconstructed function by function (original addresses in comments), our GPU renderer draws the display
lists, the disc supplies data. Owner: both have JEFF MINTER'S BLESSING to work on these games; preservation (Nuon
obsolete, the game rare) - so the reconstruction may go in the repo and release (unlike our AOT rule, which predates
this). Old t3k.exe kept as logs/t3k_native/t3k_nuance_before.exe; "Play T3K native.bat" there = a test copy with its own
userdata. Changes vs ours: stick = the game's own analog path (Step / Stiff models gone), no headless / run-ahead;
native save states (t3k_slot<N>.native-state). Ours on top (owner 2026-11-25): Back / Guide / Esc = our menu again
(Back did nothing in play as Nuon; Steam owns Guide on the Deck), Nuon button = LB; --menu / --menu=all (opens at
picture 30, --winshot counts menu presents). Smoke test: t3k play = --check (window), t3k menu = --menu=all.
**2026-11-26: Frogacuda's STABLE checkpoint** (handoff zip, tempest-native-stable-after-native.patch) merged on top: native
boot / menus / audio, scene timing (menu TIMING: ticks/s per scene, gameplay 24; Picture Framerate Original / 60 / 120
Hz, no interpolation; restart to apply), mouse / trackball, stick curve + gain. Save states only in the legacy
--logic-hz=24 --scene-hz=0 path. As received = local branch frog-stable (47bdc7a + both patches + our two commits).
DEFAULTS since (native_timing_profile.h timingFields): gameplay 22 + level-end travel 22 (2026-11-27), then 20 + 20
(owner 2026-12-12, after testing play speed; a value already in t3k_settings.txt is kept). README says so.
Old game_speed / menu_speed rows only show in that legacy path. Checks: ctest in build\ (4 tests); his
tools\run_t3k_*_checks.ps1; smoke t3k play = --check --fine-check-limit=600 (plain --check plays forever now).
**2026-11-27: his STABLE REVISION 3** (R3 handoff zip, tempest-native-stable-r3-full.patch over 47bdc7a; we never got R2 -
R3 full includes it) merged: ring mini-game fixes, web draw coverage, vector stroke / particle feedback fidelity,
time-integrated feedback, framebuffer copy (type 00100100), Z-weighted nearest planes, aspect / HUD + renderer-lifetime
(R2). Native interpolation and F6 removed by him. As received = local branch frog-r3. His recompiled T2K shader headers
(crt / glow / m7 / psy_* / scar .dxil.h: same HLSL) were NOT taken. The leftover-web bug (Level 6 / bonus rounds) is FIXED by R3 (owner tested 2026-11-27; the quad count code itself is unchanged).
His tools\run_t3k_*_checks.ps1 need his folders (tempest-profile\runs); use smoke_test.py.
Plan and open items: PLAN.md. **Since 2026-11-13 this is a Tempest Collection** (owner): arcade Tempest (1981, MAME),
T2K (Jaguar), T3K (Nuon), Space Giraffe (Steam), TxK (Vita), Tempest 4000 (Steam) - all six run from the launcher;
PLAN.md "Tempest Collection" and "Collection status and open items".


## Collection, launcher and build (full details)

### Layout
- `Tempest 2000 (1994).jag` (MD5 602bc995..., == mwenge/tempest2k `make cartridge`). Never in git.
  (Defender 2000's cartridge moved to C:\LlamatronRecomp\Private\d2k, 2026-11-22.) `BigPEmu Jaguar\` = closed-source visual reference only.
- SOURCES IN THE MAIN REPO (2026-11-22, owner: "I got criticised for splitting them before"). VENDORED (plain folders,
  tracked by the outer git; tools/vendor_cores.py did it, trimmed to what the builds read; LLAMASOFT-NOTES.txt each):
  third_party/virtualjaguar (GPL-3, was branch llamasoft-jaguar eb83a9de from 34696082) and third_party/
  NuanceResurrection (was branch llamasoft-nuon 5a6e8de3 from 12ece855; asmjit's files included). Their old git
  histories: third_party/_coregit/<name>.git + .bundle (not in git). CORE CHANGES ARE NOW COMMITTED IN THE MAIN REPO.
  PATCHED, FETCHED: third_party/mame-libretro + vita3k-libretro stay git clones (ignored); our commits as
  third_party/patches/<core>/*.patch (git format-patch from the base; verified: git am on the base == our tree). After
  a new commit in one of them, re-export its patches (package_collection.ps1 warns when counts differ).
  tools/get_third_party.sh fetches SDL (release-3.4.16), MAME @ 5f5a0774, Vita3K @ 29ad0e79 + am (download part not
  run end to end). third_party/libsndfile (1.2.2 DLL from the Python soundfile wheel, unmodified) is tracked.
  Shipped art is tracked too (art/panels, art/steam, art/sounds stings; the source pictures in art/ stay out).
- third_party/virtualjaguar: built with its own app/cmake/VJCore.cmake. A core fix may belong in Llamatron's copy too.
- third_party/SDL: SDL 3.4.16 (Llamatron's submodule commit). Not in the outer git (get_third_party.sh).
- reference/tempest2k: mwenge's source (yak.s = 68K main, src/gpu/*.gas GPU modules). Not in the outer git.
- third_party/vita3k-libretro: WizzardSK/vita3k-libretro (GPL-2) for TxK, our branch `llamasoft-vita` from libretro
  29ad0e79 (one patch: OpenSSL no-asm, so no NASM). tools\build_vita3k.bat (MSVC, Ninja Multi-Config, as upstream CI)
  -> build_vita3k\bin\Release\vita3k_libretro.dll (32 MB; needs the MSVC C++ runtime DLLs). Configure needs the
  portable Strawberry Perl in third_party\strawberry (owner approved the download) and downloads FFmpeg + curl.
  Firmware in vita_firmware\ (PSVUPDAT.PUP system, PSP2UPDAT.PUP fonts). None of these in the outer git.
- third_party/mame-libretro: libretro/mame (current MAME 0.289, commit 5f5a0774, shallow; our branch llamasoft-mame:
  the vector line export llama_mame_lines for t81's own beams, PLAN.md "t81 vectors drawn by us") for arcade Tempest (1981),
  built with only src/mame/atari/tempest.cpp by tools/build_mame.sh (Git Bash + the MinGW gcc 13.2 / GNU make in
  third_party/strawberry; SDL3 headers via -DSDLMAME_SDL3 for the libretro OSD's key table) ->
  tempest_libretro.dll (43 MB, only Windows DLLs). Romset: tempest.zip, a MERGED set (the clones in sub-folders);
  t81 offers rev 3 and Tempest Tubes (menu Version; PLAN.md item 3) - not in git.
- T3K disc: Nuance_067\Tempest 3000.nuz (2026-11-17, tools/t3k_compress.py from the .iso: the music in nuon.dat as
  Ogg Vorbis, the rest raw; core src/disc_image.cpp). t3k.exe / the play folder prefer it over the .iso. PLAN.md item 2.
  The launcher does the same (src/t3k_compress.cpp, libsndfile_x64.dll (LGPL, third_party/libsndfile, copied next to
  tempest.exe) loaded at run time): starting T3K with only an .iso asks to compress (~31 s headless, ~70 s in the
  window, one thread: a 4-thread first run coincided with a hard machine freeze 2026-11-17, probably unrelated), then
  to delete the .iso (warns when it has other hard links); "no" = never asked again (launcher settings
  t3k_offer_compress / t3k_offer_delete). Output equals the Python tool's except the Ogg serials + page CRCs (random).
  Tests: tempest.exe --compress-test=<iso> (T3KC_THREADS=N), and in a throwaway root (dummy t3k.exe, game\ = a hard
  link of the .iso) --select=2 --press-start --answers=<y/n/c...> --prompt-shots=<prefix>.
- src/lr_host.cpp: the shared libretro host for DLL cores (txk.exe: Vita3K, OpenGL on demand; t81.exe: MAME,
  software frames, mouse deltas for the spinner, save states). GET_VARIABLE answers the defaults the core declared
  (MAME takes a missing answer as an empty value). LR_LOG_DEBUG=1 shows the cores' debug log.
- T81 SPINNER DIRECTION (2026-12-03 / 04): a positive mouse x turns MAME's claw clockwise, so right went left along the
  near rim; SpinDelta negates it in play (owner: "left is right"). That also reversed the game's own choosing screens
  (owner 2026-12-04), where clockwise = right already: now not negated while QSTATE (RAM 0x0000; Atari's source
  ALCOMN.MAC / ALEXEC.MAC ROUTAD, github.com/historicalsource/tempest) is CREQRAT 0x16 (RATE YOURSELF) or CGETINI 0x12
  (high-score initials). Other codes seen: 04 play, 0A pause (QNXTSTA in 0x0001), 02 new life, 20 / 18 / 08 end of
  game, 1A dladr. RAM via our core patch 0002 llama_mame_ram(addr) (the main CPU's program space; libretro's
  retro_get_memory_data guesses Tempest's vector RAM, all zeros). T81_RAMDUMP=n (headless): RAM 0x00-0x1F every n
  frames to stderr. Tested headless: level 9 chosen with the stick right; in play right still = right on the near rim.
- T81 VERSION ON THE LAUNCHER TILE (2026-12-04, owner): UP / DOWN = REV 3 / TEMPEST TUBES, written to t81.exe's own
  userdata\t81_settings.txt "version" (SaveFileSetting keeps the other lines; t81's menu shows the same setting). Tile
  hint "VERSION" for every variant but Space Giraffe's "FLAVOUR". Missing Tubes ROMs: t81 already falls back to the
  main set with a toast. Test switch --press-down (one UP / DOWN on the selected tile at start).
- src/host.cpp: libretro host (env callbacks, options, video XRGB8888, audio, input, save states).
- src/main.cpp: SDL3 window + headless test mode.
- Shared by the programs: src/menu.cpp (the settings menu, below), src/pixfont.cpp (the launcher's glowing 5x7 font and
  glow lines - the launcher and the menus), src/crt.cpp + src/crt_menu.cpp (CRT looks and their menu section),
  src/controls.cpp (remapping), src/settings.cpp, src/runlog.cpp (started with --from-launcher: stderr and the core's
  messages -> userdata\logs\<game>.log, the previous run kept as <game>.old.log).
- src/launcher.cpp: build\tempest.exe, the Tempest Collection launcher (starts t2k.exe / t3k.exe as processes,
  Steam link for T4K). PLAN.md "Tempest Collection".
- Launcher look (2026-11-17, owner: "beautiful"): src/launcher_view.cpp, ported from the local design mockup
  tools/launcher_mockup/index.html (open in a browser; keys L titles / C covers / M motion). Portrait 3:4 cover panels
  scrolled LEFT / RIGHT (UP / DOWN = Space Giraffe's flavour), each game's logo animated in its flavour, moving
  backgrounds (motion: SG > T3K > T2K > T4K > TxK > T81; T3K / SG = feedback buffers, emitters orbit OUTSIDE the panel
  or they hide behind it), system text in a glowing 5x7 pixel font, a warp before a start. Art: tools/launcher_art.py
  (art\ -> art\panels\<id>.png + <id>_logo.png; art\ is in .gitignore, never in git); the play folder gets art\
  (package_collection.ps1). T81 cover = the colourful poster (owner). --shot saves the 90th frame;
  LAUNCHER_FB_DEBUG=1 shows the raw feedback buffer.
- Launcher stings (src/launcher_sound.cpp, tools/launcher_sounds.py -> art\sounds\, play folder sounds\): each game's
  lane sound on selecting it, its death on starting it. T81 / T3K recorded headless (T3K music level poked to 0 at
  boot), T2K from the raw samples ('tink' = a flipper landing on a lane - its claw moves silently; 'screeeam' = gotu;
  signed 8-bit, ~16 kHz by cross-correlation with a recording, tools/t2k_samplerate.py), TxK / T4K asset WAVs, SG from
  GRsounds.xwb (73 unnamed sounds, MS ADPCM decoded by the tool; SG_MOVE 21 (beep) / SG_LAUNCH 34 (phone), owner: perfect; all 73
  in art\sounds\sg_bank\). tools/wav_events.py finds onsets in recordings.
- Launcher settings menu (2026-11-18; PLAN.md item 5): Back / Esc, the shared src/menu.cpp page built in launcher.cpp
  main (sting volume, motion, hide_missing, the T3K disc actions); B still quits. Tests: --menu[=all],
  --menu-action=compress|delete (+ --answers / --prompt-shots).
- Loudness (2026-11-18; PLAN.md item 5 step 2): src/volume.cpp in t2k / t3k / t81 / txk - every game at -20.44 LUFS (owner: -16 was hot, 60% = normal; master 0..150%)
  (measured gains: tools/loudness.py on logs/loud/*.wav), x the launcher's master_volume / even_loudness (read from
  userdata\launcher_settings.txt at start), x the game's own "volume" setting; volume::Put replaces
  SDL_PutAudioStreamData (soft limiter). Prints "volume: ..." at start. Re-measure a game: record with --wav, run
  tools/loudness.py --frames file.wav:F0-F1 --target -16, update kMeasured.
- MORE LLAMASOFT (2026-11-18, owner): the last panel (Kind::Promo, id "more", gold, rainbow-band background); A opens a
  list (lview::DrawMore): Jeff's Steam games by year (kMore in launcher.cpp: Gridrunner Revolution .. I, Robot), then
  our two collections (GitHub). A on a row: steam://store/<id> when Steam is there (else the https store page);
  GitHub pages in the browser (under Wine via steam://openurl/). Art: tools/more_art.py [--download] -> art\panels\
  more.png (cover: a wall of the wide pictures) + more_<key>.png (920 x 430; Steam headers, ours from C:\Gridios\
  Launcher\assets\steam and C:\LlamatronRecomp\res\steam, copied into art\more_src\). Test: --select=6 --more=N.
- Launcher Y = Steam (src/steam_shortcut.cpp): adds TempestCollection.exe to the most recent account's shortcuts.vdf
  (binary VDF, current Steam's spelling: appname / exe lower case, StartDir with a trailing \, sortas; Steam closed
  with steam.exe -shutdown and restarted; .bak kept) + grid art (<appid>p.png / .png / _hero / _logo from steam_art\ =
  tools/steam_art.py); when already in Steam (the Deck) only the art. Owner verified on Windows 2026-11-17 (in Steam
  with the art). Deck art path untested. Tests: --steam-button, LAUNCHER_STEAM_NOT_RUNNING=1 + a fake root
  (LAUNCHER_NO_REGISTRY + STEAM_COMPAT_CLIENT_INSTALL_PATH), tools/vdf_dump.py.

### Build / test
PUBLIC RELEASE (2026-11-22, owner): tools\package_collection.ps1 -Release -> dist\release\TempestCollection\ +
dist\TempestCollection-<date>.zip (~53 MB): no game files / Vita firmware / userdata (the launcher stings ARE shipped, owner), the
Nuon BIOS replacement shipped, licences\ = licence texts + each core's patch vs its upstream base (SOURCE.txt; commit
core changes first or they are missing - it warns). Ends with a check that refuses game / owner files. The launcher
greys a game out with "game files needed" + what / where (launcher.cpp MissingGameFiles). T3K reads .iso / .mdf /
.img (a DVD .mdf == .iso). Release defaults = the owner's tune (T3K game_speed 21 + sp_top_speed 23 + sp_ramp_time 0.44 + menu_speed 30 + run_ahead 2, T2K lr ramp 20 /
0.05 / 3 + particles 1.4 + fullscreen, TxK sharp + aniso 16). README.md = the GitHub page (header res/github/,
tools/github_art.py). Tested: a copy of the release + hard-linked games (logs\reltest), all four from first start.
OWNER'S MAIN PLAY FOLDER (2026-11-26): C:\JohnGames\TempestCollection - hooked to Steam, played most; its own
userdata (never overwrite). "Refresh the play copy" = copy the changed exes / DLLs from build\ there (dated backup of
each replaced file), then test from it with --userdata=logs\... dist\TempestCollection is only packaging output. The owner copies JohnGames to the Deck themselves.
Owner 2026-11-26: Frogacuda's stable native T3K runs very well on the Deck (his handoff had only tested Windows).
Play folder (all games, for the Deck): powershell -ExecutionPolicy Bypass -File tools\package_collection.ps1 [-SkipBuild]
-> dist\TempestCollection\ (TempestCollection.exe launcher, t2k / t3k / txk / t81 + cores + C++ runtime, system\ with the
installed Vita firmware, game\ = the four games hard-linked (T3K as the .nuz), userdata\ = the play folder's own, KEPT across
packaging (2026-11-18: only files it lacks come from build\userdata - those start fullscreen, TxK at 1x for the Deck); ~0.67 GB, never publish). The Nuance core is built WITHOUT AOT (tools\build_nuance.bat;
"aot" argument -> build_nuance_aot\ for experiments): the AOT modules are translations of the game's code.
Test build: powershell -ExecutionPolicy Bypass -File tools\package.ps1 -> dist\Tempest2000\ (Tempest2000.exe, the
owner's .jag, userdata\settings.txt fullscreen = 1, README with Steam Deck steps) + dist\Tempest2000-test.zip. dist\ is not in git (the ROM is in it: never publish). Icon: tools/make_icon.py (an original claw ship) -> res/t2k.ico
(exe, res/t2k.rc) + res/icon_rgba.h (window). userdata defaults to the exe's folder.
Performance (2026-11-09): T2K_PERF=1 logs emulate / compose / present per shown frame every 5 s (--novsync is ignored
by the compositor here). 4K fullscreen CRT++: 120 fps locked, emulate ~1.7 ms, compose < 0.7 ms. Headless in play:
1.2 ms an emulated frame (the remaster skips the GPU work: 3x faster than the original's 3.8 ms); run-ahead 2 =
3.6 ms a 60 Hz frame (pictures skipped for unseen frames via GET_AUDIO_VIDEO_ENABLE, state buffer reused).
`build.bat` (clang + Ninja in the VS 18 Community env) -> build\t2k.exe.
SMOKE TEST before packaging: python -I tools/smoke_test.py [--dist] [--only ...] [--no-windows] (~1 min): every game
headless to play / attract / title, the launcher, each menu in a window, the play folder README; a table + logs/smoke/sheet.png.
Headless T2K pictures need --set=remaster=0 (with the remaster on, the native drawing is not in the picture: HUD only).
Headless: `build\t2k.exe "Tempest 2000 (1994).jag" --headless --frames=N --shot=F:file.bmp --press=F:btn[:len]
--wav=f.wav --opt=key=value --userdata=logs\ud`. Always use --userdata=logs\... for scripted runs (never the
owner's saves). Buttons are RetroPad names (b=Jag B, a=Jag A, y=Jag C, start=Option, select=Pause).
Known-good script: press b at 400/600/800/1000 (title -> level select), then any fire at 1500 -> in game by 2200.
Runs ~4-5x real time headless. Core says 60.054 fps, 48044 Hz; picture 326x240.

### macOS "._" files beside the game files (2026-11-30; a player's Deck report: T2K red screen)
- Log: "loaded ...game\._Tempest 2000 (World).j64" + "not the expected Tempest 2000 ROM (claw code differs)" +
  "remaster: install failed". A Mac copying to exFAT / FAT writes an AppleDouble "._<name>" (~4 KB) beside each file;
  the searches took the first name with "tempest" + the extension. Fix: t2k FindRom, t3k FindDisc and the launcher's
  T2K check / FindT3kDisc skip names starting "._" (T81 needs exactly tempest.zip; TxK reads the package). Test: a
  folder with a 4 KB "._Tempest 2000 (World).j64" listed before the real one -> the real ROM loads. Released v1.3.3.

### SG / T4K from outside Steam (2026-11-27; a player's request: T4K free from Amazon)
- Launcher settings sg_exe / t4k_exe = the program of a copy from elsewhere; menu "GAMES FROM OUTSIDE STEAM": choose
  its program (SDL_ShowOpenFileDialog, answer via g_pick on the main loop) / use Steam's again. Order: a chosen program
  (missing -> status "program not found") > Steam's install > DetectOwnCopy (fixed drives' Amazon Games\Library,
  GOG Games, GOG Galaxy\Games, depth 3, once a session; T4K: Win7-8 under Wine, else Win10). Entry detail drops "STEAM".
- Started by the launcher itself (CreateProcess, working dir = its folder) and watched as our own games (child);
  helpers copied next to it (T4KFolders: Win10 + Win7-8 when laid out as Steam's, else the program's folder; SG: d3d9
  + sg_helper.txt); under Wine WINEDLLOVERRIDES is set for the child (d3d9=n,b / xinput1_3,xinput1_4=n,b) and T4K
  Win10 -> Win7-8 + the Tracks_xwma rename (music) as for Steam.
- Tested with fake copies (logs\owntest: a throwaway root, LAUNCHER_DRY_URL=1 prints "would run", LAUNCHER_FAKE_WINE=1).
  NOT tested: a real Amazon / GOG copy (their builds may differ from Steam's: the helpers' hooks), the file dialog
  by hand, auto-detect on a real folder, the Deck (whether a Wine child honours WINEDLLOVERRIDES set this way).
  LAUNCHER_NO_DETECT=1 skips the folder scan.

### Space Giraffe (Steam 27800) in the launcher (2026-11-17)
- Launcher entry SPACE GIRAFFE, LEFT / RIGHT = flavour (launcher setting sg_flavour, acid default). Start: finds the
  game folder (HKCU Steam SteamPath + libraryfolders.vdf + appmanifest_27800.acf), copies the helper d3d9.dll (from
  <launcher>\Space Giraffe helper\ or build\sg\) next to SpaceGiraffePC.exe when different, rewrites the flavour line
  of sg_helper.txt there, then steam://rungameid/27800. Owner checked: speed normal at 120 fps, picture fills, menus ok.
- Helper src/sg/d3d9_proxy.cpp (tools/build_sg_helper.bat -> build\sg\d3d9.dll, 32-bit). The exe is SteamStub-wrapped
  (.bind): runtime hooks only. Dialogs via DialogBoxParamA IAT: 131 language -> English (1008), 135 flavour -> the
  button whose text has "acid" (1014 "Acid-Mix") or not (1013 "Space Giraffe NUXX"), by a POSTED BM_CLICK (calling the
  game's dialog proc directly in WM_INITDIALOG broke its start-up). D3D9: CreateDevice / Reset (vtable 16 / 16) ->
  windowed, backbuffer = monitor, WS_POPUP over the monitor, interval ONE; Present (17) counted (log every 5 s) + an
  optional max_fps cap (windowed D3D9 refuses INTERVAL_TWO). DirectInput8: the game polls GetDeviceState, range
  -1000..1000, sets NO deadzone -> menus jumped; helper sets DIPROP_DEADZONE 20% after SetDataFormat.
- MUST forward every named d3d9 export (jump stubs): D3DX looks up Direct3DShaderValidatorCreate9 at run time; without
  it: "Impossible to initialise the Neon engine" (message box hidden behind the game window).
- Game data: settings / progress in %APPDATA%\SpaceGiraffe\userprofile*.dat (binary; config.txt never written);
  SGPCLogFile.txt next to the exe. The owner's in-game resolution is 4096x2160 fullscreen (made borderless 3840).
- Tests: tools/sg_test.ps1 -Name x -Settings "k = v; k = v" [-Keep] (installs, starts via Steam, DPI-aware screenshot,
  logs); tools/pe_dialogs.py (dialog resources); tools/dinput_probe.cpp (DirectInput pads + axes). An early erratic
  stick episode was not reproduced (not the helper: it happened without it too; pad reads clean).
- Deck: launch option WINEDLLOVERRIDES="d3d9=n,b" %command% (T4K: "xinput1_3,xinput1_4=n,b"), set once by hand.
  Launcher Steam lookup (2026-11-17): roots = STEAM_COMPAT_CLIENT_INSTALL_PATH (Steam gives it to every Proton game,
  Linux path -> Z:\...) + Windows registry SteamPath; libraryfolders.vdf paths mapped the same way; "installed" =
  appmanifest found (no more registry Apps key). Copies both helpers (T4K's xinput DLLs into Win10 + Win7-8) on every
  start. Under Wine (ntdll wine_get_version) no process wait (other prefix). Tested on Windows with
  LAUNCHER_NO_REGISTRY=1 STEAM_COMPAT_CLIENT_INSTALL_PATH=/Program Files (x86)/Steam LAUNCHER_LINUX_DRIVE=C: (--shot).
  Owner tested on the Deck: works (steam:// reaches Steam).
- Launcher on the Deck, round 2 (2026-11-17): list in date order (SG between T3K and TxK). Steam entries show what to
  do when selected: not installed (A opens steam://store/<id>), helper missing, or under Wine a missing launch option
  (read from Steam's userdata\*\config\localconfig.vdf apps\<id>\LaunchOptions - read only: Steam rewrites that
  file while running, so the launcher can't set it; VdfValue unescapes \" for it). "setup needed" still starts.
  Return focus: under Wine the launcher watches Linux's process list (Z:\proc\<pid>\cmdline names the exe); when the
  game is gone (2 checks, 1 s apart) it raises itself and takes the pad back (SDL background joystick events, only
  when no watched game may run). Never seen in 90 s -> not watched (tap needed, as before). Tests on Windows:
  LAUNCHER_FAKE_WINE=1, LAUNCHER_PROC_DIR=<fake proc dir>, LAUNCHER_DRY_URL=1, --select=N with --shot.
  NOT yet tested on the Deck: whether Z:\proc shows other Proton containers' processes.
- Front: the launcher calls AllowSetForegroundWindow(ASFW_ANY) before steam://, waits for the program (SteamExe:
  SpaceGiraffePC.exe / Tempest4000.exe) as its `child`, and pushes the game's window while the launcher itself is
  still in front (first 30 s). Measured: the helper's own SetForegroundWindow is refused; the launcher's push works.
- RUMBLE (2026-12-09; owner: "the 360 version has it"): the PC exe reads pads only through DirectInput 8 (no XInput
  import; DInput can't rumble an Xbox pad) and no string mentions rumble / vibration / motor / force feedback. Its
  code is encrypted on disk (Steam DRM .bind; .text entropy 8.0), so a leftover rumble call was not ruled out (next
  step would be a memory dump of the image from the helper). Owner: "if there's none in there then let's not make it
  up" -> left as is, no rumble.
- PARKED (owner, 2026-11-17): "hi-res objects" is never saved - a game bug (also on the Deck). The profile is a memory
  copy of $005091DC..$0050A0D8 and is byte-identical after toggling it. tools/sg_memwatch.py (snapshots of .data
  while the owner toggled) found three menu entries $004D9B3C / $004D9C64 / $004D9CF8 (value 1 off / 2 on, then 2, 1),
  but setting them to 2 at start (they stayed 2) still showed and played OFF: the real switch is elsewhere, probably
  heap -> next step would be a heap scan + a pointer from .data, or hooking the code that reads it.

## Tempest 3000 - native (Frogacuda's reconstruction, 2026-11-25 on)

### T3K camera view (2026-11-29; owner: widescreen leaves much of the screen unused)
- Setting t3k_camera (PICTURE > "Camera view (LB)"; LB in play cycles it, toast "Camera: ..."): 0 Standard, 1 Close.
  LB was the Nuon button (did nothing in play); the Nuon button stays bindable (function "nuon").
- How: the renderer maps game pixels to the screen per op (t3k_native.cpp Draw, mapTo): the world into dst scaled /
  moved by Renderer::Camera, HUD ops (Op::hudAnchor, native_draw_sources.h) into the plain dst. Zooming the projected
  picture = a narrower field of view; everything is redrawn at window resolution, so it stays sharp.
- Close (src/t3k_runtime/native_camera.h): the web surface's quads' bounding box + 18 game px (10 cropped the claw on
  the top rim) fitted to the screen area (the wide view) - 6 px edges, zoom 1..1.4, web centred. Only in scene kinds
  none / settle with a web; held in death / pause; everything else eases back to 1x (time constant 0.35 s). Level 1
  (a tall web) gets ~1.2x in 16:9. Centred text (not HUD-anchored) zooms with the world.
- Not done: the feedback (trails) samples the previous picture through the CURRENT camera, so trails misregister
  slightly while the camera moves (only during the ease). A Follow mode that pans constantly should map the history
  through the previous picture's camera (kZoom uv / echo paths). Check runs: logs/cam (scratch cam_run.py: --check
  1280x720, frames 3200-4300; frame 3300 = claw on the top rim).

### T3K native nudge assist (2026-11-27; owner: "perfect", hold 0.08 s)
- Measured: the native game moves the claw by axis x 768/65536 lanes a tick (SimulationStep spreads it over the fine
  steps: 0.21 lanes a 120 Hz step at axis 90) and NEVER settles it on a lane (lane = floor(position $800DC100, 16.16));
  a sample shows in the position 3 frames later. So a 50 / 75 / 100 ms full flick moved 1.27 / 1.90 / 2.53 lanes.
- NativeLiveHost::stick_frame (once per frame, before the journal records the input, so replays match): a push from
  neutral = one lane - target ceil(cmd + 0.25) / floor(cmd - 0.25), driven at the user's top speed to target + 0.03
  (floor = the lane; the last sample >= 20, the game's deadzone); cmd = the predicted position (sum of sent axis x
  per-unit), re-synced from $800DC100 when the last 4 samples were 0. Held t3k_nudge_hold (default 0.08) -> the plain
  stick (sweep); release after a sweep stops where it is; taps during a nudge add a lane; until the hold the claw waits
  on its lane. Settings t3k_nudge (1) / t3k_nudge_hold; menu CONTROLS. Mouse mode untouched.
- Test: python -I tools/t3k_nudgetest.py [--lens 3,6,9 --axis 90 --off --hold S --log] (parallel --check runs,
  T3K_NUDGE_SCRIPT + T3K_CLAW_LOG; ~40 s). Result: every flick shorter than the hold = exactly one lane, both ways.

### T3K mouse with the pad (2026-11-29; owner tested, "good")
- Idea: Deck / Steam Controller trackpads as a spinner. Steam Input hides the raw pads from games (virtual Xbox pad,
  also under Proton). Tried first: trackpad in "Joystick" mode -> right stick, its ANGLE change = claw movement
  (scripted test exact: 87 deg = 3.87 lanes at 16 a turn). Owner REJECTED it: Joystick mode loses the trackpad's
  circular wheel haptics and felt weird. What he likes: left trackpad = mouse (Frogacuda's "Mouse / trackball"
  works well) - but mouse mode drops the pad's stick / A / RB. So now: mouse AND pad together.
- NativeLiveHost::mouse_frame (after the nudge in stick_frame, pad mode, in play): relative mouse X x t3k_pad_mouse
  (1, 0 = off; menu CONTROLS "Mouse / trackpad with the pad") x 1/64 lane a count -> sent on the left-stick axis at
  the game's rate (768/65536 lanes a tick x fine-step fraction), >= 20 (deadzone), <= 90, remainder carried (cap 3
  lanes); a frame with mouse movement in flight overrides stick + nudge. Mouse buttons ORed in as in mouse mode
  (left 0x4000 fire, right 0x1000 Nuon, middle 8 zapper). Relative mouse mode on in pad mode while it is on. The
  game's spinner device is not used (it cannot be ORed with the pad's analog record).
- Test: T3K_MOUSE_SCRIPT=start,counts,frames[,period] + T3K_CLAW_LOG=1 (check runs, either mode). 4 counts x 30
  frames = 1.875 lanes exactly, both ways; a fast flick (30 x 8) = 3.75 lanes, axis held at 90 for ~12 frames.
  Mouse mode needs --check-mouse (--check forces controller=auto). Open: mouse mode's own rate is NOT measured - in
  --check-mouse the claw drifts ~0.14 lanes a frame without any script; compare a run with / without the script.
- 2026-12-03 (owner): in "Mouse / trackball" mode the pad's buttons could be bound in the menu but did nothing (only
  Back, read by the collection menu). The mouse record now also takes t3k_menu::NuonButtons(the pad's held, as bound)
  and the pad's d-pad (same bits as pad mode); the claw stays on the mouse, the stick is not used in mouse mode.
- 2026-12-08 a player: the spinner turned the claw the wrong way. CONTROLS "Spinner / mouse direction"
  (t3k_mouse_reverse, Normal / Reversed; shown in mouse mode or with the pad's mouse on) flips the real mouse X
  in both paths (sample_sdl_mouse sign, padMouse_); scripted motion in check runs is not flipped. As T2K / T81.
- 2026-12-03 a player: "a noticeable lag in the death or level-end animation, only while a pad button is held".
  NOT reproduced. Test switch T3K_HOLD_BUTTONS=<hex>[:picture] (check runs; hold from a picture in play - menus
  wait for every button's release, TempestAnimatedMenu.h:50, so holding from boot stalls the run). --check-combat +
  TEMPEST_CHECK_PATTERN=1, hold 1 from 3300: identical timeline (each death 350 pictures; only the game-over screen
  is skipped by the held button, as in the original), same wall time. --live-check (real-time pacing) x 3 each:
  slow frames (> 12 ms) 0 / 15 / 0 with the button vs 0 / 0 / 0 without = noise. Game code reading buttons in death /
  level clear (TempestSessionDeath cancelled(), LevelClear marked_input()) only sets flag 2 of 800DC274 (skip when
  flag 1 is set too). Not tested: a real pad held (controls::Held -> NuonButtons, Hotkeys), the Deck, fire (0x4000)
  held in a live run. Waiting for: which button, PC or Deck, a video.
- T2K has a native rotary path (yak.s readrotary / rroco; hidden "Controller Type" option unlocked by Pause on both
  pads on the Options screen, sysflags bit 6; p1 rotary = bit 3) and the Virtual Jaguar core emulates it
  (RETRO_DEVICE_JAG_ROTARY, mouse X); host.cpp sets plain joypad. Not used: see "T2K spinner / mouse" (2026-12-06).

### T3K save states at 120 Hz (2026-12-01; owner asked 2026-11-27 "can we add them back?")
- Frogacuda's native states (phase checkpoint + the phase's input / clock journal, replayed muted and verified) only
  worked in the 24 Hz mode. Archive version 2 (native_state_archive.h kNativeStateVersion; v1 still read) adds what
  the 120 Hz mode keeps outside RAM: NativeLiveHost::Checkpoint gets the virtual clock, authored / scene-fine / fine /
  gameplay counters, step, step and pending scene (its rate check was 15-60: 120 refused - "restore failed (host)");
  NativeMenuFlow::Checkpoint gets the jump remainders, the background scene timing, simulationFrames (and a
  not-archived scenesOpen: a save is refused if a scene timing was open at the phase checkpoint); NativeContinuation
  gets fineTiming + t3k_main's simulationTiming (NativeSimulationTiming::Saved: step, NativeFractionalValues incl. each
  object's FractionalMovement / Approach, contacts, fire edge). Load: restore it, flow.attach_timing (not
  configure_timing: that resets the jump). The services checksum of a v1 state is computed in the v1 layout
  (StateWriter::version) - else "services did not reproduce exactly".
- Test: tools/t3k_state_pair.ps1 (plain vs save + later load, end RAM must MATCH). 120 Hz: menus (3000), play (4500,
  5000, 5500, 6000), after a death (7000), level start (8200) all MATCH; a fresh process loads; a live window run
  (real clocks) loads; 24 Hz v2 MATCH, a v1 state from the old build loads. Test hooks (check runs): T3K_HASH_EVERY=N
  (RAM checksum every N pictures), T3K_DUMP_AT=N:prefix (the four banks), "Native final memory" at the end.
  Two harness artifacts found on the way, both intended behaviour in real play: input is suppressed after a load until
  every button is up (now skipped in check runs: scripted fire is always held), and the high-score keeper writes the
  saved table back after a load (--set=keep_high_scores=0 for comparisons).
- Load time = the phase's replay: in play a phase is one picture (40 ms a load); menus / attract / the level clear
  (which holds the whole bonus round) replay from their start: 2000 pictures of attract = 0.77 s here (a late bonus
  round save maybe ~4 s, the Deck slower). State files ~43 MB.

### T3K bonus round ending at once (2026-12-01)
- FIXED: a bonus round (warp game, TempestSessionWarpSkip.h) sometimes ended at once with 0 points.
  The course event word 0x800B4D70 (0xFE missed gate / 0xFF finished) is written back by the bonus preparation
  (0x201008B0) on the frames after the round's loop ends and was never cleared at the next round's start, so the
  first sample read the stale end event. Now cleared in the round's setup. Measured with --check-warp running two
  rounds back to back (temporary edit): after round 1 event=FE; round 2 lasted 741 pictures (fail animation only)
  before the fix, 4,101 (played to a real miss) after.

### T3K level progress + start level (2026-12-01)
- The game saves nothing. The highest level the setup screen / level selector reach is the C-main register c[3]
  (CollectionDriverState::c[3]; boot 14 = "level 15"). A password raises it to 16 + 2 x its index (table of 58 name
  pointers at $801136EC: index 6 "ychen" -> 28 = level 29; index 56 -> 128 = level 129; index 57 "chupacabra" toggles
  flag 32 in $801133A8, likely the invulnerability cheat, and unlocks nothing); the end of a game raises it to
  (level - 1) & ~1 (80020BFC; session.context[9] = 0-based level). The setup labels (8001A5F4) print c[3] + 1 and
  the password for it. (Our port refused c[3] > 127 until 2026-12-06 - see "T3K NOSDAFLOSSIE crash".)
- t3k_main.cpp keepProgress(): userdata\t3k_progress.txt (furthest_level=<shown>) records the highest c[3], or what
  the game in progress will credit (so quitting mid-game keeps it); at the main menu / setup c[3] = max(c[3],
  remembered (setting t3k_keep_progress), setting t3k_start_level - 1) = exactly what typing that password does.
  Settings: "Remember furthest level" On/Off, "Start level (as its password)" Default / 17, 19 .. 127. A chosen start
  level is then also remembered (as a typed password would be). Applied before the phase checkpoint (save states).
- Scripted runs leave it alone; T3K_CHECK_PROGRESS=1 lets a --check run use it and prints "Native progress: ...".
  Tested: file 29 -> maximum 29 at setup; --set=t3k_start_level=41 -> 41, file rewritten 41.
- Cheat "Invulnerable (CHUPACABRA)" (cheat_invulnerable, native_live_host.h): the password's flag 32 of $801133A8;
  each level start sets $800BA358 = 0 with it (else 0x121), we also set that at once in play. Kept set while on,
  cleared once when switched off (so the typed password still works with the setting off). Tested --check-combat
  level 13, TEMPEST_CHECK_PATTERN=1 (no fire), 3000 updates: off = all 3 lives lost, on = none lost.

### T3K NOSDAFLOSSIE crash (2026-12-06; a player: "entering the level password NOSDAFLOSSIE crashes the game")
- NOSDAFLOSSIE = password index 56 -> c[3] = 128 = "level 129" (table dumped with T3K_DUMP_AT: 55 "gorau" = 127,
  56 "nosdaflossie" = 129, 57 "chupacabra" = the cheat). prepare_game_menu_labels refused maximumLevel > 127, so
  the setup screen after the password failed and the game stopped. The original handles 128 (session: level >
  maximum -> 128); the label reads table index 56 fine. Cap raised to 128 (no password or game end goes higher);
  progress file / Start level setting now go to 129 too.
- Level 129 = the secret level "FATUOUS FLAMINGO FISSION" (own web); plays. Test: logs\ud_pw\t3k_progress.txt
  furthest_level=129, T3K_CHECK_PROGRESS=1 TEMPEST_CHECK_LEVEL=128 t3k.exe --check-combat (the combat check now takes
  any unlocked level, one page-down per 8): "Native selected level 129", 1200 updates, pictures ~6100-8000.

### T3K audio late after a freeze (2026-12-05; a player at levels 70-80, Windows 11, .nuz: "game froze a bit,
    then the audio was off-sync with gameplay")
- Cause: the mixer's clock is the wall clock (audio_target = (now - epoch) * 500 blocks/s + 16), so after a stall it
  mixes every missed block in one frame and the host queued them all to SDL: the sound card had played silence
  meanwhile, so from then on everything sounds late by the freeze's length, for the rest of the session. Small
  level-start hitches (music decode, 30-120 ms measured) add up the same way over a long game.
- Measured (--live-check, T3K_AUDIO_LOG=1 prints the queue each 60 frames; T3K_TEST_STALL=<frame>:<ms> freezes once):
  normal 36-56 ms queued; 1000:1500 -> 1498-1518 ms queued to the end of the run.
- FIX (native_live_host.h commit_frame): when queued + the new audio > 100 ms, the oldest new audio (the frozen
  moment) is dropped down to 40 ms (logged with T3K_AUDIO_LOG). Same run: 1464 ms dropped at frame 1001, a real
  hitch's 118 ms at 4743, ends at 36-42 ms. Without a stall nothing is dropped (46-54 ms). T3K_AUDIO_NO_TRIM=1 = old
  way. Not tested: the player's own freeze (cause unknown), the Deck (bigger frames at lower rates: queue still under
  100 ms?).

### T3K level-start sound gap (2026-12-06; after the T2K sound fix, owner: "let's try it for T3K")
- T3K's mixer follows the wall clock and normally keeps 35-56 ms queued, so drift was never the problem. But with
  SOUND_LOG=1 (src/audio_pace.cpp now feeds T3K's device too) a --live-check ran dry at ~22.5 s in every run: "53 ms
  without new sound, 0.2 ms was queued". NUANCE_NUZLOG=1 showed the cause: a track's opening read (2048 sectors =
  1048576 frames, ~33 s of music) was decoded on the game thread, 33-44 ms; the level-start work around it makes the
  gap longer than any reasonable cushion. (Later chunks were already prefetched on a worker.)
- FIX (disc_image.cpp startWarm): at open, a background thread decodes every music segment's opening read with its own
  file + decoder, exactly as the caller would (19 tracks, 76 MB, ~0.6 s on one core); decodeFrames copies from it
  ("warm", 0.2 ms). After a warm copy the next prefetch decodes up to its chunk FROM THE START, not by seeking, so
  every later byte is as before. NUZ_NO_WARM=1 = the old way. Test t3k_disc_warm (ctest; skips without the disc):
  10 reads incl. interleaved tracks and a replayed track, 28 MB identical warm and cold.
- Measured after: level 1's track "warm, 0.2 ms on the caller", --live-check 31 s, no underruns. The title track at
  boot is still read before the warm start is done (decoded, ~44 ms) - while the sound is still priming: no gap.
- Not tested: the Deck (slower decode: the warm start takes longer; a level started before it finishes decodes on the
  caller as before). An .iso disc reads raw sectors (no decode, no gap).

## Tempest 3000 - the Nuance era (HISTORY: replaced by the native T3K on 2026-11-25; kept for reference)

### Where we are (end of 2026-11-17, evening; start here next time)
Latest (2026-11-22): Defender 2000 moved to C:\LlamatronRecomp (see the top); t2k.exe is Tempest 2000 only again.
All committed; play folder current (dist\TempestCollection, ~0.67 GB; the owner plays it from Steam on Windows and on
the Steam Deck). THE TO-DO LIST: PLAN.md "Collection status and open items". NEXT: item 5 step 2 (master volume + normalised loudness);
step 1 (the launcher's settings menu shell + T3K disc again + launcher options) done 2026-11-18. Also done late 2026-11-17: the launcher's T3K disc
compression (item 4). Done 2026-11-17 from it: the menus
(restyle + one layout), T3K disc compression, T81 versions, T3K infinite lives. Left: the PUBLISH version (only when
the owner decides; its prep notes are under item 4: no AOT, the launcher's T3K compression, no owner saves), maybe a
launcher settings screen, maybe more T3K cheats (god mode, max level), Neon Mode much later. PLAN.md "Watch list": a
one-off TxK no-music + hang (logs exist now). Decided against / parked: PLAN.md.
Waiting on the owner's Deck checks: the new menus with the pad (Fullscreen Left / Right, the folds); a possible T3K
hitch at a level start (a track's first 32 s of music decodes on the emulation thread, 28-43 ms here); T81's wide
framing in play on Tempest Tubes.
2026-11-17 evening's work (details in PLAN.md items 1-6 and the sections here):
- T3K: the disc as .nuz (tools/t3k_compress.py, core src/disc_image.cpp; nuon.dat = 19 music tracks, 32 kHz); the core
  without AOT; stick modes Step / Stiff / Left-right (Momentum and Off removed); "Restart the game" (power-on snapshot
  in memory, t3kscores::Restart); infinite lives (cheat_inf_lives).
- T2K: Renderer Remaster / Emulation (setting native), melt sliders gone. T81: Version (rev 3 / Tempest Tubes, reloaded
  in place, ROMs checked by CRC first), CRT+ / CRT++ (GPU renderer). All: the menus, the run logs.
- Tools from the session: tools/iso_list.py, t3k_datmap.py, t3k_musicrate.py, wav_compare.py.

### T3K nudges adding up (2026-11-24)
- Owner: a few small nudges sometimes made a 2-lane move. A flick held just past sp_repeat_delay (7+ fields) became a
  sweep; the model had already finished the nudge (it runs ~4 fields ahead of the seen claw), so sp_release off ("stop
  where seen") stopped half way (0.5 lane), and the next nudge went round(p) + 1 (up to 1.5 lanes). Now: sp_goal keeps
  the nudge's lane (a release never stops short of it) and a nudge from between lanes goes to the next centre that
  way. Measured (scratch script; t3k_steptest.py all ok): flick 7 fields 0.5 -> 1.0, three 8-field flicks 2.8 -> 3.0.

### T3K spikes at the level end (2026-11-24, owner's states logs/t3k/spikes/s1_start + s2_end, "Bonio of Doom")
- Owner: "every lane has a tiny green spike, the descent feels like luck". From s2_end, descents after holding right /
  left 0-45 fields (every lane) all survived EXCEPT ending on the lane of the enemy sitting on the rim as the level
  ended ("CAUGHT YOU!!" during the drop, level replayed). s1_start's death was also CAUGHT YOU (in play).
  CORRECTED by the owner's own testing: the stubs DO kill, but shots clear them - pick the lane early and keep firing;
  a late move or a sweep runs into one. My runs survived because the claw kept firing on its lane (auto shooting).
  In the drop the zoom feedback smears the stubs into long green streaks on every lane. Runs: logs/t3k/spikes/sw.

### T3K stray web shard (2026-11-24, owner's state logs/t3k/pink/owner_pink.state)
- A pink / red slab above (and below) the web that stayed across levels and deaths: live pictures (the draw gate =
  every window picture) read web quads at $800BACF0 up to an all-zero record, but the game never clears that list, so
  a smaller web after a bigger one drew the old web's last quads. Now the count comes as the module's (806AD454):
  [[$20100020] + $900] + $28, bits 8-12. Headless shots without --gate=2 never showed it (captures stop where MPE0 did).

### T3K jump (2026-11-22)
- The game HAS a jump: Nuon R shoulder (our RB, and RT since 2026-11-22, owner). From play_f3150, R lifts the claw off the rim (camera pulls back), lands
  ~30 fields later; the top-right HUD number (x2 -> 1) = jumps left. A = fire, B = Superzapper; C buttons / L: nothing
  in play. VM Labs design doc 09/02/99 (arstechnica PDF) planned a "Hover" (fuel meter) instead of T2K's jump, plus
  Guided Missiles, Rapid Fire, A.I. Droid. Disc speech/sound names (end of nuon.dat): "homing missiles", "superzapper
  recharge", "remote destroyer", "thrust", "glide control", "auto shooting"; no "hover" / "jump". Shots: logs/t3k/jump3.
  Not checked: how jumps are refilled, whether holding R longer hovers.
- The jump's particle burst = type 00310108 with w4 bit 0 (never seen before: the owner's log_emulated caught it).
  Native now (PLAN.md "The small types"); repro: play_f3150 + --press=3155:r:90, pictures 1042-1048.

### T3K run-ahead + Step nudge fix (2026-11-18; PLAN.md item 8)
- Lag: d-pad -> picture 5 fields inside the game. Step mode had 2 more + lost / half nudges (stuck check counted from the
  first picture, per field): fixed; tools/t3k_steptest.py [--state --f0 --phase] checks nudges / three / wiggle / sweep.
  T3K_STEP_LOG=1 logs the model.
- Run-ahead: setting run_ahead 0-4 (menu CONTROLS, default Off); core nuance_ra_save / nuance_ra_load (fast snapshot,
  no code flush), host nuon::RaSave / RaLoad, window emulation thread only (headless runs never run ahead). Auto-lowered
  per session when over budget. Tests: T3K_RA_SIM=N[:F0] (headless cost + T3K_RA_SLOW=1 for the file state),
  T3K_RA_LOG=1 (window: shown picture per field). Mind: a headless shot after hidden fields shows the hidden picture.
  Only in play (web on screen, not a warp). Core state outside the save state must go in the snapshot (capture.cpp
  CaptureRaState); the rewind clears interpreter caches + MPE3's compiled code. TEST FROM BOOT, IN THE WINDOW, WITH THE
  GATE (--gate=2 headless): play-state-only tests missed the owner's flicker and boot crash (2026-11-18). Core switches:
  NUANCE_RA_FLUSH / NUANCE_RA_FULLMEM / NUANCE_RA_STATS. The boot is not exact across any save / load (play is).
- After building the core, copy build_nuance\nuance_libretro.dll to build\ (t3k's copy step only runs when t3k relinks).

### T3K stick: step mode, owner's tuning, game-over input (2026-11-17)
- stick_mode step (default; menu STICK): a push past sp_deadzone (0.20, 30% hysteresis) = exactly one lane (rapid
  nudges add up); held sp_repeat_delay it sweeps (from sp_ramp_start of sp_top_speed over sp_ramp_time); release
  after a sweep: sp_release off (owner's default: stops where seen, mo_err = 0 as the model trails the game) / back
  (last lane passed by the SEEN claw, a centre within sp_back_grace 0.15 counts as reached) / nearest / ahead. Reverse
  = release + a nudge. No lead past a nudge's end (it overshot). Headless (logs/t3k/step, from play_f2700): nudge
  7 -> 8, three -> 10, wiggle RLRRL 8 7 8 9 8; first move 4 fields after the push (the game's late read).
- Owner's tune = the defaults ("as good as we can get it for now"): sp_release off, sp_repeat_delay 0.10,
  sp_ramp_time 0.30, sp_ramp_start 0.30, sp_step_time 0.09; stiff keeps the owner's earlier tune. (Momentum and Off
  were removed 2026-11-17.)
- No input on the title after a game over (every stick mode): the claw object stays in the pool from the first level
  select on, so ClawControl took every later menu for play. Now "in play" = the newest picture draws the web surface
  (SpeedControl::web, both renderers); else the stick is the d-pad. Rejected markers: pool handler $800B3090 (drops
  mid-play), a $800DC100 rewrite probe (not rewritten each picture). A save state from play_f2700 goes black after its
  game over even with the stick off (state artifact; from boot it's fine).
- Still open there: T3K cheats (infinite lives in the menu since 2026-11-17; god mode not found; max level
  candidates untested - "T3K menu cleanup, save states"); interpolation for everything + run-ahead (not needed now).

### T3K background spin / death "kaleidoscope" (2026-11-16, owner's state logs/t3k/rot/owner_rot.state)
- CORRECTED 2026-11-17: the kaleidoscope in the WINDOW was ours: the zoom angle was read unsigned ($FF70 = 359.21
  deg), fine for a whole step (headless) but the window splits a step across presents (angle x step) -> ~90 deg a
  present. Now signed (t3k_native.cpp). Test spin in the WINDOW (--winshot), not only headless --nativeshot.
  States: logs/t3k/states/l3warp_f2860 / l3death_f3450 (level 3).
  Then the warp's four-pointed star (original: a soft rounded square): tools/t3k_zoomfit2.py (per-picture zoom fit
  from --span 00300004) showed the zoom step exact (our map + entry fade about 16/128, floored: err 0.27); the cause
  was sharp_vectors - the thin centre sparkle, amplified x1.23 a picture, grew spikes. Pictures with a brightening
  zoom (fade > 1: only the warps, 84 pictures each) now draw vectors the original way. A warp seen from a save state
  starts its feedback from black (no history): compare from logs/t3k/states/lsel_f2400 (up, up, a = level 3). Original note: The zoom feedback's angle (entry 00300004 w6, copied each
  picture by $8001F736 from the background preset's +$40 into $800B84BC) comes from per-level presets: three blocks
  at $8075FB30 / FC30 / FD30 ($100 apart), loaded from disc data (ISO 0x2C041CCC: "0000 A1C0 0280 ... FF70 4C5F ...").
  "Crosseyed and Painless" has rotation $FF70 = -0.79 deg a picture; level 1 has 0 in play. A death's feedback keeps
  88% of each picture, so with the spin the trails become the kaleidoscope. T3K_ZOOM_LOG=1 prints every zoom entry.
- Level select with right presses 24 fields apart only reached levels 1, 7 (V Sign) and 15 (Dark Side of the Moo):
  the claw fix above was measured on those three.

### T3K claw on every level (2026-11-16)
- Owner: controls differed by level (close on some, slow / stiff on others). Cause: the claw is an object in the pool
  $8003C000..$80040000 and its slot depends on the level ($8003E9E0 on level 1-2, $8003EA50 on others); ClawControl
  only looked at $8003E9E0, so elsewhere the stick fell back to the plain d-pad. Now ClawControl::FindClaw finds the
  slot (flags +12 = $80000401, position +0 = $800DC100) and re-scans when it moves. --clawlog prints the slot too.
- Measured (tools/t3k_clawlevels.py; aligned pushes, levels 1 / 7 / 15): the same path until the web's end.
  The game moves ~1.69x the driver's GameSpeed per input on every level (the position feedback absorbs it).

### T3K menu cleanup, save states (2026-11-16)
- Menu DISPLAY: Renderer = native_view (1 Remaster, default now; 0 Emulation); Remaster options (wide screens, smooth
  motion = native_interpolate, vector lines) and Emulation's picture blend show only with their renderer. high_res
  setting / --hires removed (the core keeps its code). F7 still cycles the test views 2 / 3 (they name themselves).
- On screen: nothing while every picture is native; an orange "New effect - shown emulated (type X)" note for 3 s
  after an emulated picture in Remaster.
- Save states: menu GAME Save slot 1-5 -> userdata\states\t3k_slot<n>.state (~62 MB); done by the emulation thread
  between fields (also while parked for the menu). Test: --statetest=N:save|load (window, at present N).
- Core fix: retro_unserialize re-points the pad block (ControllerInitialize only runs at boot), so a session started
  from a state takes input now (the old "--press after --loadstate does nothing" bug).
- Cheats (paused by the owner): lives = $800BAC7C (a register spill of the game's context save at $80010200; holding
  it at 3 keeps the game going through deaths). No "caught" flag found in sys / MPE3 memory yet. Max level (15 at
  the menu) candidates: 800B2F4C 80139048 801B72AC 8024670C (untested).

### T3K game speed + warp speed (2026-11-16)
- 2026-11-22 smooth motion = the whole picture (owner: 20-22 pictures/s felt steppy): InterpolatePicture blends
  vectors (as before), the web surface (64 vertices, the same each picture; it moves 1.5-5.5 game px a picture), discs
  (paired by entry type (Op::type) + index, per disc only if it moved <= 30 px), numbers and planes. The title dot
  field 0031000E is left out (its indices aren't the same dots). Test: T3K_WEBDUMP=1 headless (web moves, disc
  pairing quality per type). Lag unchanged (up to one picture, as before).
- 2026-11-22 (owner): three speeds. Play = the web surface AND the claw object (FindClawSlot) -> game_speed (menu
  label "Play speed"); warp -> warp_speed; everything else (title, options, level select, high scores) -> menu_speed
  (default 30). Each change ramps over warp_ramp. T3K_SPEED_LOG prints warp / web / claw; checked boot -> game over ->
  second game (logs/t3k/speed4). Level select draws the web without the claw; the title after a game over has the claw
  without the web. Bonus levels not checked.
- game_speed = pictures a second, any 15-60 (default 24, owner); replaces flip_cap (--flipcap=F still works: 60 / F).
  warp_speed (default 60, 0 = off) + warp_ramp (s, default 0.5): src/t3k_main.cpp SpeedControl sets the core's flip
  interval after every field. Warp = a picture with zoom feedback and no web surface (warps between levels and after a
  death, also game over); from the capture's entries headless, from the native picture in the window (the draw gate
  leaves the capture empty). Pacing: each ring Slot carries its interval. Measured: warps 43-58 pictures/s (the core's
  round budget caps them; the hardware estimate was 52-54), window holds 2 refreshes in the warp, 5 in play (120 Hz).
- Display list types per screen: NUANCE_ENTRYLOG + tools/t3k_census.py. Memory searches by label:
  tools/t3k_classsearch.py, tools/t3k_labelsearch.py (no single warp flag in memory: object-pool words only).
  T3K_SPEED_LOG=1 (headless): warp / rate / interval / flips every 10 fields.

### T3K wide screens (2026-11-16)
- Setting widescreen (default 1, menu Display "Wide screens"): native pictures fill any window wider than 4:3 (16:10,
  16:9, 21:9 checked); narrower windows get bars. Renderer::Draw / Seed / Redraw take a view around the 4:3 dst; the
  feedback textures cover the view, full-width fills / planes (built 360 px wider each side) / zoom / ripple (shader
  view uniform) carry on past the edges, and the game already places particles, dots, streaks there. HUD stays in its
  4:3 spots. 4:3 unchanged (nativecheck play 2.39, boot 1.09). Tests: --nativeaspect=W:H with --nativeshot,
  --winsize=WxH (window, not fullscreen). Shots: logs/t3k/wide/.
- 2026-12-03 (player request): Aspect ratio choice 16:10 added (menu: 4:3 / 16:10 / 16:9 / 21:9); fills a 1680x1050
  window edge to edge, HUD in the wide corners (logs/t3k1610/).
- Same day: Aspect ratio "Auto (fit screen)", the DEFAULT when native_aspect is unset: the output's own shape, clamped
  to 4:3..21:9. Saved choices stay. Checked 1680x1050 / 1920x1080 / 2520x1080: all filled edge to edge.

### T3K options (2026-11-17, found, NOT kept - owner: not needed for now)
- Options word $801133A8: bit $10 = backgrounds on (no visible change in play even via the game's own menu), bit $02 =
  "nomen-clo-matic" level names; other bits are game state (in play it reads $14). FX level $8011344C (default 9),
  music level $80113450 (default 14), u32. Menu code: MPE3 $80020CB8.. (eor $10 / eor 2, then rewrites the menu text).
- Volumes reach the sound engine only by a call: start-up code $800206E6 calls $80022184(music << 25, fx << 25) once
  (between boot fields 10 and 34; the pause sliders call it too). Defaults are in memory from field 2, so a keeper
  would write the saved values at field 2 (untested). MediaOpen(2, "NUON.DAT") at boot is the disc's data file
  (device 2 = DVD), not a save. Tools: --memdump also writes _mpe1 / _mpe2; tools/t3k_optsearch.py (label search
  over dumps), tools/t3k_state3.py (A/B/A state compare); NUANCE_WATCH=<addr> + NUANCE_NOJIT=1 NUANCE_NOAOT=1 found
  the menu code.

### T3K high scores (2026-11-16)
- The game saves nothing (BIOS log: no flash / MemDev calls; it has level passwords). Table: 8 x u32 scores at
  $80113420 (defaults 10000 9123 8456 7789 6123 5456 4789 3123); names only in the high-score screen text at $8010C3A0
  ("^Pn:^X " + 14-char name + "^M" + 10-char score digits). src/t3k_scores.cpp restores userdata\t3k_highscores.txt
  (score|name lines) once the defaults are in memory, saves on change (every 60 fields) and at exit; a run whose
  table isn't the defaults (a later save state) neither restores nor saves. Setting keep_high_scores.
- Score $800DC240 (u32), lives probably $800DC274. Core NUANCE_BIOSLOG=1 (first 20 calls per BIOS index, 2 = all).
- Known bug: headless --press after --loadstate does nothing (from boot it works). Options / fx / music levels
  not saved yet.

### T3K native renderer (reference; state end of 2026-11-15, see "Where we are" above for newer)
Owner: decouple game speed from frame rate, Steam Deck = min spec -> draw T3K's display lists natively on the GPU
instead of emulating its renderer MPEs; the renderer work is the priority. Ordered to-do: PLAN.md "Native renderer
status" (end of the T3K section); per-type details in the PLAN sections above it.
- Model: every picture = a display list (64-byte entries at $8004E040, type = last word) drawn by MPE0-2 in bands after
  an MPE1 pre-pass; often feedback of the previous picture. 18 entry types in all. Takeover is per WHOLE picture:
  a picture is native only if every entry type in it is ported, else the emulated picture is shown.
- Code: core third_party\NuanceResurrection (branch llamasoft-nuon) src/capture.cpp publishes each picture's entries
  + the bus words MPE0 read (+ mode 2: its frame buffer = ground truth) at the flip; host src/t3k_native.{h,cpp}
  (BuildPicture -> ops; Renderer with two window-sized feedback textures; Interpolate). t3k.exe keys: F7 native_view
  (0 off, 1 native pictures, 2 vectors over emulated, 3 vectors alone), F6 native_interpolate.
- Ported + verified: 00710001 vector shapes, 00000300 fill, 00300004 zoom feedback, 0011000B web surface, 0010000D
  glowing number (score / title 3000; tools/t3k_textfit.py).
- VERIFY every type with ground truth, never with screenshots: NUANCE_ONLYTYPES=<done types> T3K_NATIVE_FORCE=1
  t3k.exe --headless ... --nativecheck=F0:F1:<dir> (per-picture mean error + truth | native | diff images). Decode
  a module with --disasm=F:3:<lib addr>:N, NUANCE_SPANLOG=<type> (pixel rows read / written + entry words, job word),
  NUANCE_PCLOG=<local pc> + NUANCE_NOJIT=1 + NUANCE_AOT_SKIP=<module prefix> (registers inside one module), NUANCE_ENTRYLOG
  + NUANCE_ENTRYDATA=1 (lists + data per picture), NUANCE_SKIPTYPE (what a type draws), NUANCE_NODRAW (cost).
- Python models: tools/t3k_vecmodel.py, t3k_linefit.py, t3k_vecrender.py, t3k_zoomfit.py, t3k_webfit.py,
  t3k_census.py, t3k_interpcheck.py.
- Ported + verified 2026-11-15 (later): 00310108 (draws nothing in play), 00310309 particles, 00310209 dot images,
  0031020E disc shapes, 00310010 disc grid (all GPU discs, Op::kBlobs), 00500005 ring (an image, the glyph path).
  Whole play pictures, no forcing: every play picture tested is complete (2701-2960, 2881-2960 with an explosion,
  3151-3299), mean error 2.80-2.86 against the full emulated pictures.
- Step 3 DONE (PLAN.md "Step 3: the draw gate"): with native_view 1 (F7) + native_skip 1 the emulated renderers skip
  every native picture (core nuance_set_picture_callback; pictures built from live memory): play 2.2-2.4x less
  emulation time. Native from the menus on (boot / title still emulated). Tests: t3k --gate=1 (live == captured) /
  --gate=2 (skip) headless, T3K_GATE_LOG=1.
- 2026-11-16: no "controller configuration has changed" screen at boot (core nuance_set_pad_present_at_boot; t3k setting
  skip_controller_screen, default 1). Boot route now: a at 900 / 1300 / 1700 / 2100 / 2500 (no start at 400); play
  ~3000. Every picture is native now, boot logo included (0031000E, 00310409, 0000000F ported). Native: YCrCb pipeline (GPU renderer + src/shaders/ycc_*.hlsl), point-ring sign fix; open: orange patches
  on the brightest warp / bonus screens.
- 2026-11-16: claw feel study done for TxK; T3K stick_mode stiff (T2K feel + lane settle) is the default and the
  owner likes it (PLAN.md "Claw feel study" Results). Momentum (TxK feel) and Off were removed 2026-11-17 (owner): Step, Stiff, Left/right remain.
- Was next (owner 2026-11-15): the claw feel study (PLAN.md "Claw feel study: TxK and Tempest 4000") - measure TxK / T4K
  claw response, tune T2K / T3K controls; then T3K game speed; step 4 (interpolate-all) only if still needed; YCrCb
  pipeline (polish).
- Workflow per type (tools from 2026-11-15): t3k --disasm=F:3:<lib>:N > m.dis; tools/t3k_annotate.py m.dis (local pcs,
  helpers); tools/t3k_logrun.py --state play_f2900 --span <type> --entries --out logs/t3k/<x>/run; a fit script on
  tools/t3k_spanlib.py (prepare / predict); unsure of a value -> --pc <local pcs> --interp <lib lo>-<hi> --pictures
  P0:P1 --pix; port; --only <done types> --nativecheck with T3K_CHECK_MASK=<span log>. Read Nuance's instruction code
  before guessing semantics.
- Save states: t3k --savestate=F:file / --loadstate=F:file (continues at F + 1); play states in logs\t3k\states\
  (play_f2700 / 2900 / 3000 / 3150). Start investigation runs from these, not from boot.
- Pixel loads in the MPE modules: Y byte << 22, Cr / Cb signed (byte - 128) << 22, Z byte << 24. PCLOG inside a module:
  NUANCE_NOJIT=1 NUANCE_AOT_SKIP=<lib prefix covering every chunk-start module> (timeline slips: same-run data only).

## TxK

### TxK 2015 PC beta (2026-12-04; Frogacuda's gift to the project)
- What: the January 2015 "TxK VR DEMO" (Llamasoft's Oculus DK2 build, TxK-DK2.exe v1.06, 32-bit D3D11, FMOD) made
  playable by Frogacuda's TxKLauncher (github.com/Frogacuda/TxK-VR-Demo-OpenXR-and-2D-Mod, release v0.1.0): it writes a
  patched copy (TxK-Desktop.exe + txk_game_capture.dll) into its data folder: 2D fullscreen on the monitor or OpenXR VR,
  the full campaign unlocked, gameplay at 60 ticks (--gameplay-hz 75), rendering at the display's rate. It checks
  TxK-DK2.exe's SHA-256 (6d5ed0cc...ccc0) before patching.
- Files: his release has the demo's own installer TxKVRDemoSetup.exe (NSIS 3.0a2, unsigned, asks for admin; 151 MB) +
  TxKLauncher-0.1.0-Windows-x64.zip. Installed with `/S /D=C:\Tempest2k\TxK VR Demo` (no registry / shortcut lines in
  its TxKDemo.nsi), the launcher zip unpacked into the same folder. Gitignored; game data, never in git or a release
  (the release check refuses TxK-DK2.exe and anything under "TxK VR Demo\"). His launcher binary is not shipped in our
  release either (not asked yet).
- Collection: the TxK entry's variant (UP / DOWN, hint "VERSION"; setting txk_version = vita | pc) shows only when
  "TxK VR Demo\TxK-DK2.exe" is in build\ / game\ / the repo folder (FindTxkPc). PC BETA runs
  `TxKLauncher.exe --launch monitor --source <folder> --data-dir userdata\txk_pc` (first start copies ~148 MB there).
  Its game window belongs to the grandchild TxK-Desktop.exe: child_window_exe makes the launcher push that window to the
  front; TxKLauncher ends with the game, so the launcher comes back by itself (tested: front = TxK-Desktop at 15 s,
  launcher front again after the game ended). Packaging hard-links the folder into game\.
- VR (added 2026-12-04, owner's request for players with headsets; UNTESTED, no headset here): txk_version = vr,
  UP / DOWN cycles PS VITA -> PC BETA -> PC BETA VR, the VR step only offered when an OpenXR runtime is active
  (HKLM\SOFTWARE\Khronos\OpenXR\1 ActiveRuntime, or XR_RUNTIME_JSON; LAUNCHER_FAKE_OPENXR=1 pretends, for tests).
  Chosen without one: "no VR runtime" + help, it doesn't start. Runs `--launch vr` (his txk_openxr_probe.exe host
  starts TxK-Stereo-Capture.exe; that is the window pushed to the front; XInput needs no focus). Same data folder =
  same save as monitor mode. His launcher's defaults: 2x supersampling, 60 ticks. In VR: LB recentres, Start pauses,
  Y quits from the title. To check with a player's report: the launcher's full screen stays on the monitor meanwhile.
- VR WITH A PSVR2 (2026-12-06; a player, PSVR2 through SteamVR 2.19.6: "says it is loading but just returns to the
  launcher"). His openxr.log: "DXGI swapchain formats: 29 91 2 10 24 40 55 45 20" then "Probe stopped: The runtime
  does not support the selected TxK projection color format" - the probe wants linear R8G8B8A8_UNORM (28); this
  runtime offers only the sRGB 8-bit ones (29, 91). Same from his TxKLauncher alone (not ours). His probe's env
  TXK_OPENXR_SRGB=1 ("TxK projection input color: sRGB") fixed it: plays at ~85-90 fps, colours good (player).
  Launcher: a VR start whose openxr.log changed and has that line starts again at once with TXK_OPENXR_SRGB=1 and
  remembers it (userdata\txk_pc_vr.txt color = srgb; set for VR starts only, taken away otherwise; logged in
  txk_pc_start.log "VR colour:"). Test: LAUNCHER_FAKE_OPENXR=1 LAUNCHER_TEST_VR_RETRY_ON="Enumerate runtime
  extensions" (what a start without a headset stops at), build\userdata txk_version = vr, --select=4 --press-start:
  one retry with sRGB, file written, no second retry. To tell Frogacuda (an issue on his repo).
- VR PADS (same player: "no controllers worked (dualsense or ds4)" - his test was his launcher alone, no helper;
  in the collection the helper only forwarded in VR). The helper now does the pad in VR (g_vr_pads, exe
  TxK-Stereo-Capture.exe): XInput pads, else SDL's HIDAPI pads (ReadSdlPad, SDL started at the first call - no save
  states in VR), pad 1 always connected, the game's import on our function (Steam's overlay). No menu / bindings /
  states / hooks. Test: TXKPC_TEST_VR=1 makes the monitor game take that path: log "VR: pads only", "import -> ours",
  ~4000 calls in 25 s (the game polls). Presses with a DualSense: owner's hands / the player.
- OUR MENU IN THE BETA (2026-12-04): src\txkpc\txkpc_helper.cpp, 32-bit xinput1_3.dll (tools\build_txkpc_helper.bat:
  CMake + Ninja + cl in the vcvars32 env, SDL3 static 32-bit, fxc shaders -> build_txkpc\, copied to build\txkpc\;
  packaging -> <play folder>\txkpc\). The launcher copies it into userdata\txk_pc\Game before each start (his
  launcher rewrites only its own files there). The game (32-bit D3D11, FMOD, XInput 1.3 ordinal 2 only) loads it.
  - Monitor mode only (exe TxK-Desktop.exe); in VR (TxK-Stereo-Capture.exe) it only forwards (his bridge uses LB to
    recentre there, and the menu couldn't be seen in the headset). TXKPC_OFF=1: forwarding only.
  - Back opens the menu: Present is hooked through the vtable of a throwaway swap chain (made at the first
    XInputGetState, not in DllMain); at the next Present the game's frame is copied, then the helper loops INSIDE
    Present (pumping the window's messages, reading the pad + arrows / Enter / Esc) drawing frozen frame + menu until
    it closes - the game is paused whatever it was doing. Menu = menu.cpp drawn by SDL's software renderer into a
    surface at ~1080 lines (4K: 1920x1080), uploaded to a dynamic texture, composited premultiplied (ONE,
    INV_SRC_ALPHA: SDL's blending into a clear surface gives premultiplied colour); D3D state kept with
    SwapDeviceContextState. After a long pause his bridge does not catch up (game_capture.cpp: nextTick = now when
    now >= nextTick + tickPeriod).
  - Bindings: controls.cpp functions fire / zap / x / y / jump (RT) / start / options (the game's Back), default
    LB = options; hold (the game's own LB: the claw hold, level select on the title) = LT since 2026-12-04 (owner:
    "we're missing a button"; as the Vita's L; before, nothing sent the game's LB); dpad + sticks pass through; Back never reaches the game; buttons held when the menu closes are held
    back until released. The first connected pad in ANY XInput slot is the game's slot 1.
  - Prompts patched in memory (exact strings, 0-padded): "...OR _3SELECT TO QUIT" -> LB, "PRESS SELECT TO CHANGE
    MODE" -> LB, "BACK: OPTIONS  Y: QUIT" -> "LB: ...". NOT the "<Circle> button Back" help lines: Back there means
    going back (B). The game's prompts show PlayStation symbols (it came from the PS4 build) - left as they are.
  - Volume: FMOD_System_Create caught through the exe's import table; FMOD_ChannelGroup_SetVolume on the master group
    = volume::Gain() (master x even loudness x the menu's Volume). Loudness measured with TXKPC_WAV=1 (FMOD's WAV
    writer, output type 3, fmodoutput.wav in the game folder): -13.45 LUFS in play -> x0.447 (volume.cpp "txkpc").
  - Halo (t4k | original -> --halo <demo>\Assets\TheDot64.dds) and Game speed (60 | 75 -> --gameplay-hz 75) are in
    userdata\txkpc_settings.txt; the launcher reads them at the start (FileSetting).
  - "Return to launcher": WM_CLOSE to the game window; it quits cleanly, TxKLauncher exits 0, the launcher comes back.
  - Tests: TXKPC_TEST="<present>:<button>[:<len>],..." and TXKPC_SHOT="<present>:<file.bmp>,..." (presents counted
    with the menu's; ~120 per second on a 120 Hz screen; the title is up by ~1400). The menu remembers the last row.
  - Unexplained once: the very first scripted run didn't open the menu on a 6-present Back (no request seen); every
    run since did. Watch for a missed Back in players' reports.
- SAVE STATES - feasibility (2026-12-04; owner: "TxK plays loooong"). Probe (TXKPC_PROBE=1, src\txkpc\probe.h): the C
  runtime makes ONE private heap (HeapCreate at start-up) and every game allocation goes there (~104 MB live, ~1500
  allocations / s in play, live grows ~55 KB/s); no D3D objects are made during play (731 buffers by the start of a
  game, then none); FMOD: 73 sounds at start, one stream per music track (createStream / Sound::release); two worker
  threads (exe+0b4a8c). PROTOTYPE (TXKPC_ARENA=1, src\txkpc\arena.h): that heap is served by our allocator from one
  reserved 1 GB range (its bookkeeping inside it), D3D buffers / textures / views get a never-returned AddRef and
  Sound::release does nothing (old states can't point at freed objects); save = copy [range start, bump) + the exe's
  .data while the game waits in Present (menu "SAVE STATE (TEST)"), load = write them back there. RESULT: in RAM, in
  the same session, level 1: the picture right after loading = the picture at the save (score, enemies, ship), and
  the game plays on (25 s+, no crash). 114 MB heap + 434 KB data per state; ~20 ms.
  NOT SOLVED: across sessions (from disk after a restart) - the saved memory holds pointers to this session's D3D
  objects, FMOD objects and handles, which differ next time (and the range must be reserved at a fixed address). Ideas:
  record every external object by creation order and swap old -> new pointers on load (start-up creation looks
  deterministic: check), or keep the current session's values at the words that held external pointers at the save.
  Not tested yet: loading across a level change / death / game over / title, music after a load across tracks.
  ACROSS SESSIONS - WORKS (2026-12-04, commit e95b8fd, still behind TXKPC_ARENA; state file = userdata\
  txkpc_state_test.bin + .map.txt side file). Saved in one session, loaded at the title of a new one: the play goes on
  frame for frame like the session that saved (18 shots over 4 s compared), sound on (owner watched + listened). How:
  - SAME HEAP LAYOUT EVERY SESSION: start-up and play allocate alike (3 sessions saved at one moment: all 63435 blocks
    the same place / class / size), but the C runtime copies the environment into the heap first (a longer variable
    moved every later block: the game's stack held this session's addresses -> crash). The exe's runtime gets an empty
    environment (GetEnvironmentStringsW hooked; the exe reads no variable by name). A load compares the two sessions'
    start-up block chains (the state carries its baseline = heap at the first Present) and refuses a difference.
  - OUTSIDE OBJECTS: all 304 non-buffer D3D objects + FMOD sounds / system are made in the same order every session
    (checked): mapped old -> new by kind + creation index; the ~50 live buffers are saved with their contents and made
    again; streams by name. .data: words that differed between the two start-ups and haven't changed since keep this
    session's value (the /GS security cookie, EncodePointer'd pointers: restoring the old cookie would crash at the next
    return). The exe makes no other-heap allocations (GetProcessHeap imported but unused: measured).
  - EXE AT A FIXED ADDRESS: the heap holds ~49K exe pointers (vtables; 45.8K are return addresses the engine's allocator
    records, only 27 distinct) and ~170 data words that fall in the exe's range in the same 272-byte objects (ground
    truth: two saves of one moment at two exe bases). Moving every in-range word by the delta broke the enemies (owner:
    "enemies would come onto the web and then fall away immediately"); the relocation-table rule caught only 6%. So the
    helper relaunches the game from TxK-Desktop.fixed.exe (the same bytes, DYNAMIC_BASE cleared, + its manifest) at the
    C runtime's first HeapCreate and waits for it (Frogacuda's launcher rewrites TxK-Desktop.exe every start, so that
    file is never touched); the exe is then always at 0x400000 and a state from another base is refused. Replacing the
    exe file (= a new random base before) then loading: frame for frame again. The launcher finds the window under
    either name.
  - Arena at 0x20000000 (512 MB reserved; the exe is not large address aware).
  STILL OPEN: a load after a REBOOT (system DLLs move: pointers into them from the heap unmeasured - owner to test:
  save, reboot, load); timers after a long gap (QPC / GetTickCount values in the heap); loads across level change /
  death / game over; which music plays after a load across tracks; ~210 MB per state (compress: Windows Compression
  API); slots in the menu; Frogacuda's bridge keeps its own state (not saved; background oscillators etc.). Test bug
  fixed: a TXKPC_SHOT before the first menu set the overlay's device and the menu never opened (the old "first Back
  didn't open" flake). Research tools: TXKPC_PROBE_D3D (probe_d3d.h), the .map.txt side file (objects, heaps, memory
  map), a crash log (vectored handler: address, registers, exe return addresses), build_txkpc\xinput1_3.map;
  scratch scripts classify / diff2 / owners / layout / relocs / textptrs / ptrpos.py (not kept).
  TIMERS + LEVELS + DEATHS + GAME OVER (2026-12-04, scripted bot: fire held, 40-frame left / right sweeps; level 1
  ends ~frame 19200 with it):
  - TIMERS DON'T MATTER: TXKPC_SKEW=<s> (test) moves the exe's clocks (QPC, GetTickCount, timeGetTime,
    GetSystemTimeAsFileTime). Saved with clocks +1 day, loaded with +0 and with +2 days: the two loads frame for frame
    alike (the game runs on frames, not stored times).
  - LEVEL CHANGE: saved near the end of level 1, loaded at the title: warp, bonus tunnel, "NEW RESTART BEST SET",
    level 2. Saved on level 2 (after such a load), loaded in a fresh game mid-play on level 1: 24 shots frame for frame
    like the session that saved. A death after the load (lives 2 -> 1), play on ~8000 frames. No input after a load:
    game over -> title; the same state loaded again from there: back on level 2, plays on.
  - FIXED ON THE WAY: (1) render target views are made during play (180 by level 1's end, a few alive): a creation-
    index mapping met a stale one after the level change (crash: Release through a null vtable slot, exe+79973). Now
    tracked like buffers (resource + description; Release hooked), saved, made again on the resource's counterpart
    (the swap chain's back buffer recorded as kind 103). State file v2. (2) Our own D3D calls (menu overlay, test
    screenshots) were kept alive and numbered: a 33 MB staging texture per screenshot filled the 2 GB address space
    (free 1042 -> 144 MB), and the menu's objects shifted the creation order. Calls whose return address is in our DLL
    are left alone (FromUs) - except during a load, whose remade buffers / views are the game's (else the next save
    left them out and loading that save met stale buffers: crash in IASetVertexBuffers). Address space now steady
    (~960-1000 MB free in play after a load; 1134 MB at start, the 512 MB arena reservation included).
  - Tests: MENU_HOME=1 (src/menu.cpp: every opening at the top, sections closed: scripts that open the menu more than
    once); the periodic XInput log line shows free address space + the largest block.
  THE FEATURE (2026-12-04): ON BY DEFAULT in monitor mode (setting txkpc_states = 1, menu "Save states (next start)";
  read at the game's start: Off runs the game exactly as before - no arena, no fixed-base relaunch; TXKPC_ARENA=0
  also turns it off). Menu SAVE STATES: Save slot 1-5 (state_slot), Save state (stays open, toast "State saved in
  slot N"), Load state (closes at once; else a toast: "This slot is empty", "...from another version", "...can't be
  loaded here" (exe place / start-up layout), "...damaged"); both show the slot's save time. Files:
  userdata\states\txkpc_slotN.state (written to .tmp, then replaced). FORMAT v3: the 44-byte header, then ONE deflate
  stream (third_party/miniz 2.2.0, MIT, level 1, streamed in 1 MB pieces - no whole-state copy in the 32-bit process):
  heap, .data, baseline heap + .data + exe place, buffers, RTVs, and the objects list (was the .map.txt side file,
  now only with TXKPC_MAPFILE=1). Measured: 214 MB -> 21 MB, save 0.28 s, load 0.41 s. Tested: saved in slot 2 in one
  session, the empty slot 3 refused with its toast, slot 2 loaded at the title of a fresh session: 18 shots over
  2700 frames alike (the ~2% pixel difference = Frogacuda's bridge's background streaks, not saved; steady, not
  growing). Pitfall found: at the file's end miniz still holds output with all input read - inflate must be called
  with no input then (else "damaged").
  QUIT HUNG AFTER A LOAD (owner, 2026-12-04, play folder): loaded a state saved in an earlier session, played, "Return
  to launcher": the game hung (music on). Thread stacks (scratch stacks.py: WOW64 contexts + module return addresses,
  read-only): the main thread in WaitForSingleObject(INFINITE) at exe+9415 (shutdown, from exe+800e3 -> 404800 ->
  4066f0 -> 409400): the loader-thread record [0x576734] = {thread handle, quit flag, event handle} lives in the heap;
  the load had put back the SAVING session's handle numbers (0x870 / 0x86c), which in this session were two unrelated
  semaphores. The worker waits on this session's event, never signalled. My earlier tests had equal handle numbers in
  every session (TxKLauncher from a script); the owner's sessions (from the collection's launcher) differ.
  FIX: the .data rule for the heap too - a word that differs between the two start-up baselines and is unchanged in
  the state takes this session's baseline value (the layouts are proven alike, so such a word is per-session: handles,
  EncodePointer'd values, other-heap / driver pointers made at start-up) - EXCEPT words fix() translates (buffers,
  views, D3D / FMOD objects by creation index): those first (this session's start-up buffers may be released by then:
  the rule alone crashed in d3d11). Measured with TXKPC_TEST_HANDLES=64 (test: 64 events made first, every later handle
  number shifts): rule off (TXKPC_TEST_NO_HEAP_RULE=1) = the owner's hang, reproduced; rule on = 1915 heap words swapped
  (16 handles, ~150 pointers, ~1870 encoded values), 118 objects mapped, plays 18 shots alike, quits cleanly. Rule for
  only the handles: quits, but a crash logged at exit (stale encoded pointers); for only pointers: crash in d3d11
  (buffers, before the objects-first order). Owner's states need no new save (the rule works on any v3 file).
- STATE REFUSED "START-UP LAID THE HEAP OUT DIFFERENTLY" (2026-12-07; owner's state saved in a level 2 -> 3 warp would
  not load in any later session, his or the test copy's). NOT the save file (unchanged since Dec 5; two different save
  files both start with 146887 blocks). The saving session's baseline had 55927 blocks, every later one 55933: the
  same chain plus 6 x 7832-byte game objects (vtable 0x515e70) that the saving session made just AFTER its baseline
  (first Present) - a worker thread racing the baseline. (The old message's "after 0 blocks" = sizes differ, never
  compared.) FIX (arena LoadFile): chains compared as far as both go; the longer one's extra blocks must sit at the
  same places in the other session's later heap (the saved heap, or this session's live heap). Owner's state then
  loaded and played the warp into level 3 (logs\warp\load_sheet.png).
  RECIPES (same day): that load also logged 9 objects with no counterpart (input layout, vertex shader, 4 pixel
  shaders, blend / depth / sampler state). Probably the Steam overlay's (play folder through Steam; it draws with
  the game's device): a fresh session through a whole warp makes NO new objects (27 at the title, 27 after). Still
  made robust: shaders / input layouts / state objects keep their inputs (KeepRecipe, kept alive), the state file
  carries them after the MusicRec ("RCP1"; optional: older states load as before), a load maps an old object to this
  session's one with the same recipe or makes it (MakeFromRecipe) - by content, not creation order. Test switch
  TXKPC_TEST_SAVE=<present>:<file>. Tested: saved in level 2 after the bot's warp, loaded at the title of a new
  session: 27 recipes found, 0 missing, 0.9% pixel difference (bridge streaks). Scratch tools: basecmp.py (compares
  two states' start-up block chains). Play folder helper refreshed (.2026-12-07.bak). Owner to retest a warp state.
  Test copy logs\txxx...\Game now uses a copy of the owner's debug_savedata.dat (the old one: logs\warp\).
- TxK PC BETA: WARP AND BONUS ROUNDS (2026-12-07; a player who knows the game well, mostly about VR; the owner wanted
  the Vita's warp feel). Game object G = [0x59381c], claw = [G+0x680] (claw+0x1c = G), bonus = [G+0x70c8] (class
  "bonus", vtable 0x50ce84: 0 update 0x40e270, 1 0x410380, 2 rings HUD 0x411080, 3 dtor, 4 init 0x40be60).
  - WARP between levels = claw state 5 (claw+0xfc; entered at 0x41ab82, update 0x418d30). Per game frame: x (claw
    +0x210) += 0.05 G108 + 0.15 G248 - 0.2 G120, y (+0x218) += 0.05 G10c + 0.15 (G727c - G250) - 0.2 G124, clamped
    +-2.5 / +-1.5. Measured (TXKPC_WARPLOG): G108 / G10c = stick x 0.5, up positive; tilt terms 0 on a monitor (VR's
    "drifted to the top" = the headset feeding tilt, not looked at). Linear, no inertia. PS VITA eboot 0x81022aea: the
    SAME formula and constants (stick G+0xe0 / 0xe4); its stick y grows downward = the inverted feel; its smoothing
    (the owner's "inertia") not found in the code. BUILT (helper WarpSteer, setting warp_steer = 1, GAME > "Steering in
    warps and rings": PS Vita / Original): in state 5, unpaused, the stick is an acceleration (y inverted; accel 1.6,
    friction 1.4 /s, by the clock: top speed ~1.1 units/s, coasts ~0.8 after release; TXKPC_WARP_ACCEL / _FRICTION for
    tuning), the position written each pad read and the game handed a centred stick; a position changed by anything
    else (state load, the d-pad term) is taken as it is. Measured on the owner's warp state: up -> y falls (the view
    sinks), 2 s to the edge, coasts and settles after release; end of warp normal. Feel: owner to judge.
  - BONUS ROUND KIND: init picks it from a bonus counter, kind = [G+0x6f50] & 1 at bonus+0xc (0 rings, 1 green path;
    the demo alternates). The PS Vita picks it from the level's bit 4 (eboot ubfx at 0x81036d56 for the message; the
    same bit stored into its bonus object): levels 1-16 rings, 17-32 path ...
  - FAILURE MESSAGE SWAPPED (player): 0x4361ba tests the LEVEL's bit 4 (as the Vita) but the demo's kind is the
    counter's: helper PatchBonusMessage -> call BonusKindTest (tests [[ebx+70c8]+0c] & 1). Verified on level 1: rings
    "YOU MISSED A RING", path "YOU STRAYED FROM THE GREEN PATH" (was "MISSED A RING").
  - TRIGGER: the frame code (0x431edf) starts a bonus round when byte [G+0x6f84] is set (starter 0x435730 clears it).
    Test switch TXKPC_TEST_POKE=<present>:<G offset hex>:<value>[:1] (e.g. 2990:6f50:1,3000:6f84:1:1 = path). Menu
    TEST (DURING PLAY) > "Start a bonus round: rings / green path" (only in play; mid-level the level's enemies / SHOOT
    ME labels linger; the round ends into the next level). Tested through the menu with MENU_HOME=1.
  - RINGS STICK Y (player: "supposed to be inverted vertically"): the update copies G108 / G10c; only the rings use y
    (the path overwrites it at 0x40e3ce). With warp_steer = 1: fld [ecx+10Ch] at 0x40e292 -> call RingsStickY (fld,
    fchs; no flags touched). Rings already have inertia of their own: velocity bonus +0x70 / 0x78 (+= stick x
    +0xa4c / 0xa54, x0.9 per frame when centred, clamped by +0xa48 / 0xa50: 0.04 sideways, 0.12 up / down - y is 3x
    faster), position +0x30 / 0x38 (y reaches +-4.02 in ~0.5 s), z +0x40.
  - RINGS HUD MARKERS (player: "don't move correctly"; NOT changed): the X marker = bonus+0xc8 (= x velocity) x +0x88
    x 6, the Y marker = +0xd0 (= - y velocity) x 4 (0x411080) - they show velocity and drift back when coasting; the
    rulers' ticks scroll with the position mod 1 (+0x18 / +0x20). What the final game shows: not checked (compare on
    the Vita by hand). Also NOT looked at: rings "spinning like crazy", points for empty space (in my runs points came
    with green rings passed at the centre), the path camera (looks down the tube's middle on a monitor: VR's eye).
  - WARP DRIFT (owner, same evening, after trying it: "better but not quite ... in TxK Vita the control fights the
    player a little, it drifts and you need to constantly work to stay centred"). The Vita's warp update (0x81022aea)
    adds 0.05 x stick + 0.15 x one other field per axis (x: [r4+0x208], written 0x810244b2 / 0x81024536 as a position
    difference; y: [r1+0x9c] - [r4+0x210]) - not traced further; the eboot links libSceMotion (tilt) but nothing tied it
    to the warp. Built a stand-in: warp_steer = 1 adds a wandering push (2 sines per axis, fresh phases each warp,
    kDrift 0.8 units/s^2) + a push away from the centre (kPush 0.4 x position); warp_steer = 2 = PS Vita without the
    drift (menu "Steering in warps and rings": 3 choices). TXKPC_WARP_DRIFT / _PUSH for tuning. Measured at 0.55 / 0.35
    from slot 4 (the warp state), hands off: wanders ~1 unit in 8 s, the warp ends normally. Feel: owner.
  - GREEN PATH CAMERA (owner: "the camera tracks the player ... riding the wall of the tube, hard to see that wall;
    ideally centred in the tube"). Bonus rounds have their own frame (0x435830; the main camera 0x4339eb does NOT run:
    G+0x70 / 0x71a0 frozen): look-at 0x47cb00 at 0x435c61, eye = (sin a, cos a, 0), a = bonus +0xb8 + +0x10 - ON the
    wall at the player's angle (path radius 1.2), target (0, cos a, 6), up (0, -1, 0) (TXKPC_TUBELOG=n logs them).
    Helper HookBonusLookAt scales eye x / y + target y towards the axis in green path rounds (kind 1): setting
    tube_camera 1 (default) = 0.4 of the way out (tube looks centred, ship well inside), 2 = on the axis (whole tube,
    ship near the top edge), 0 = original; glides in over 0.5 s. Shots: logs\tube\cmp.png (rows original / axis /
    0.4). Test switch TXKPC_TUBE_EYE=<f>. Not played by hand. Rings round untouched.
  - BONUS KINDS: only two in either game (PC update / draw: kind 0 rings, 1 path, anything else does nothing; the Vita's
    trophies "COMPLETED RINGS / PATH BONUS ROUND"). "TRAVERSE THE SOUL TUNNEL", "SUPER PLEASURE WARP" ... = a ~50-line
    slogan list. Variants: path 8 layouts (table 0x56dc10, by G+0x60), rings 8 layouts (0x50c590, by G+0x5c). (Owner:
    T2K / T3K have a third "indentation" round; TxK doesn't - fine unless the player says otherwise.)
  - RINGS VITA vs PC (owner: "compare to make it more accurate"). Vita update 0x81018e4a (fields 8 bytes lower than the
    PC's; stick = G+0xe0 / 0xe4 as its warp, no tilt term; rotated by -spin as the PC). Same code shape, different
    numbers: PC per layout (table 0x50c590: +0x4c x 10 = x top, / 20 = accel; +0x5c x x top = y top, / 20 = accel;
    layout 0: x 0.002 / 0.04, y 0.006 / 0.12; 3-7 slower), damping 0.9 when centred; Vita FIXED for every layout:
    x accel 0.005 top 0.2, y accel 0.01 top 0.03, damping 0.95. The 0.97 / 0.0001 / 0.3 / 0.4 terms and the +-4 height
    stops are alike. (Guess: the VR demo slowed the sideways swing for comfort.) BUILT (helper RingsVita, with
    warp_steer 1 / 2): the Vita's four written into the round (+0xa48..54, used only by the update; Original puts the
    layout's own back, computed from the table so a state can't fool it) + 0x40e49f's damping load reads g_rings_damp
    (0.95 / 0.9; the 0.9 constant is shared by ~20 places). Measured: stick left -> x velocity -0.2 within ~25 frames
    (was 0.04). Not compared yet: the Vita's ring layouts (its own table, another format, ~0x81070e10), the HUD markers
    (Vita's HUD reads -vx at +0xa8 as the PC's +0xb8; their scale not compared). Feel: owner / the player.
  - RINGS COURSES + SPIN + SPEED (owner: "the PC layouts are a little boring - are we missing something? spinning =
    the rings should rotate?"). Courses: hand-made lists (PC table 0x564f74 -> 8 courses, Vita 0x81083df8 (file
    0x83df8)); entries 32 bytes: dx, dy doubles, type int at +0x18 (0 ring, 1 speed x1.1, 3 end, 4 gap, 5 / 6 spin
    faster / slower, 7 / 8 kick +-0.1); the spawner 0x40e0c0 walks it (bonus +0xa88 list, +0xa84 index). SAME 8 courses
    in both, same order: 0, 3, 5, 6, 7 byte-identical; 1 (same types, other positions), 2 (Vita: fewer speed-ups, one
    spin ring more), 4 (Vita: fewer speed-ups at the end) differ a little. NOT missing anything. Layout 0 = 33 plain /
    speed-up entries (the dull one); spin rings in 1, 2 (Vita), 4, 6, 7. Ring handler: PC bonusRing (vtable 0x50ce9c)
    0x412fb9 switch on +0x168, Vita 0x8101b148 on +0x140 - same cases. THE DIFFERENCES = pace: spin step per spin ring
    PC 0.0004 / Vita 0.002 (5x); forward speed PC per layout 0.01-0.06 (table +0x48) / Vita -0.14 for all (init
    0x8101a54e; 4.7x layout 0's 0.03); sideways top 0.04 / 0.2 (5x). Looks like the VR demo slowed the round ~5x for
    comfort. BUILT with PS Vita steering: spin step via g_ring_spin (fadd / fsub at 0x4130bb / 0x4130cf redirected
    once, RedirectFpuOperand), forward speed set to -0.14 once per round (TXKPC_RINGS_SPEED=<v> test). Measured on
    layout 7: speed 0.045 -> 0.14, speed-ups still stack (0.154, 0.169); the hands-off bot misses a ring soon (FAIL).
    Spin not seen in a run (the bot never flies through a spin ring). The rings' own look: mesh style per layout
    (0x40c8a0, 8 builders by table 0x56eb48; layout record fields 1-16); the Vita's records (0x8106fc40, 16 floats)
    have far larger fields 4-6 (e.g. 2.5 / 0.5 / 0.7 vs 0 / 0.05 / 0.07) but its generator differs (a wave shape per
    layout, table 0x8108874c) - not ported. TXKPC_BONUSLOG also logs "rings course" (type counts) once per round.
  - Research tools: TXKPC_WARPLOG=n, TXKPC_BONUSLOG=n (bonus fields + "path" lines: rings / roll), stick test presses stu / std. Scratch:
    pe.py (PE image, refs, disp_uses), vita.py (eboot Thumb disassembly, movw/movt refs), run_beta.py; copies kept
    in logs\txk_research\ (not in git; run_beta.py drives the test copy logs\txxx...\ with env switches).
  Play folder helper refreshed (.2026-12-07b.bak = the save-state build). Owner to test by hand.
- PLAYSTATION / OTHER PADS (2026-12-04; owner: "I can't make my dualsense work" - the game reads only XInput): the
  helper reads SDL's HIDAPI gamepads (DualSense, DualShock 4, Switch Pro ...) as an Xbox pad when no XInput pad is
  connected (ReadSdlPad; by position: Cross = A, Circle = B; Create AND the touchpad click = Back = our menu; Options =
  Start). Only HIDAPI: SDL's XInput, RawInput, DirectInput and WGI hints off (DirectInput / WGI would CoInitialize the
  game's thread). Events off (SDL_UpdateGamepads, at most every 2 ms; a new pad looked for twice a second). The first
  40 button changes are logged ("SDL pad buttons"). TXKPC_NO_SDL_PADS=1 turns it off. Found here: the owner's
  DualSense over Bluetooth, also with Steam running; presses NOT tested by me (no hands) - the owner's log will say.
  SAVE STATES PITFALL: SDL started at the first XInput call (before the start-up baseline) changed the baseline (83K
  words) and a load from a session without it crashed in Frogacuda's txk_game_capture.dll. Now SDL starts at the first
  Present, right after the baseline, whatever pads there are: loads across the change fine (1915 words as before).
  Also measured: a new helper build does NOT move the game's DLLs (87 modules at the same places, slot4 / slot5 maps);
  ~80K heap words point into the helper itself (76K = return addresses in arena::Alloc, 4K = &g_lock, a few SDL
  blitters): stale stack contents the game copies into heap blocks, never used - they change with every helper build
  and the heap rule gives them this session's values (harmless).
  OWNER'S TEST (2026-12-04, Steam Input off): Create opened the menu, nothing else worked - yet the log had every
  press ("SDL pad buttons 1000 / 0008 / 0100 ..."). The log also had ONE XInputGetState call (present 0): the game asks
  once at its start and, told "not connected", never asks again (Steam Input works: its virtual pad is there from the
  start). SDL's pads start at the first Present, too late. FIX: pad 1 is always reported connected (idle without a
  pad) - the game asks every frame; also every session starts alike, pad or none. My tests had missed it: TXKPC_TEST
  presses made ReadPad report a pad from the first call. TXKPC_TEST_LATE=1 (test) holds the presses back until SDL's
  start: with it a game starts and the ship moves. TXKPC_TEST_OLD_CONNECT=1 (test) = the old "not connected": a state
  saved so loads, plays and quits in a fixed session (1914 heap words, as usual).
- THE DECK (owner, 2026-12-04: "the game plays well, but we can't access the menu"): under Wine a DLL next to the
  program is used only with a native-first override, so Wine's own xinput1_3 ran and our helper never loaded (no menu,
  no save states / volume / bindings). The launcher now sets WINEDLLOVERRIDES for the beta's start (xinput1_3=n,b; his
  launcher and the game inherit it) - struct WineOverride in launcher.cpp: OURS IN FRONT OF PROTON'S OWN VALUE (Proton
  sets WINEDLLOVERRIDES itself: steam.exe=b and its graphics DLLs), put back after. The T4K / Space Giraffe start (own
  copies) used to REPLACE the variable - now the same struct. Dry run (LAUNCHER_FAKE_WINE=1 LAUNCHER_DRY_URL=1, a
  Proton-like WINEDLLOVERRIDES): "xinput1_3=n,b;steam.exe=b;d3d11=n;dxgi=n". The helper loads the real XInput by full
  path in the system folder, as the T4K helper does (that one owner-verified on the Deck 2026-11-17). NOT tested on the
  Deck: the helper itself under Proton (arena, the fixed-base relaunch, the D3D11 overlay under DXVK, SDL).
- DECK, STILL NO MENU (owner, 2026-12-04, after the WINEDLLOVERRIDES change): original controls, and the intro
  triangle off centre. Not reproduced here: at a faked 1280x800 desktop (helper TXKPC_TEST_DESKTOP=WxH hooks the game's
  _TxkDesktopRect@8) the triangle is centred, as at 4K. The fixed-base relaunch passes the environment on (only the
  game's C runtime sees an empty one). Diagnosis needs the Deck: the launcher now writes userdata\logs\txk_pc_start.log
  at each beta start (helper found / copied, under Wine, the WINEDLLOVERRIDES passed, the command); with the helper
  loaded the game copy has txkpc_helper.log (userdata\txk_pc\Game).
  Owner: the Deck folder is the play folder copied whole; no helper log there after a Deck run, so the helper never
  loaded. His installer only copies files (+ uninstall registry keys); his launcher never deletes from the game copy.
  It sends the game's stdout / stderr to userdata\txk_pc\monitor.log: under Wine the launcher now also adds WINEDEBUG
  err+all,+loaddll after Proton's own value, so that file shows which xinput1_3 was loaded, or the error.
  DECK LOGS (owner, 2026-12-04): txk_pc_start.log = helper found + copied, under Wine yes, WINEDLLOVERRIDES =
  "xinput1_3=n,b;dxgi=n;steam.exe=b;..." (Proton's list after ours), the right command; monitor.log EMPTY, no helper log.
  So the variable set in our process never reached the game: Wine reads WINEDLLOVERRIDES (and WINEDEBUG) on the Linux
  side of a process, which SetEnvironmentVariableW doesn't change (the Space Giraffe / T4K Deck setups only ever worked
  through a Steam launch option, set by hand). FIX: under Wine the launcher writes Wine's per-program registry setting
  HKCU\Software\Wine\AppDefaults\<exe>\DllOverrides xinput1_3 = native,builtin for TxK-Desktop.exe,
  TxK-Desktop.fixed.exe and TxK-Stereo-Capture.exe (WineAppOverride; in the shortcut's Proton prefix, kept; logged in
  txk_pc_start.log). WINEDEBUG dropped again. Tested only with LAUNCHER_FAKE_WINE on Windows (keys written, then
  removed). The Space Giraffe / T4K own-copy starts still use the environment way (would need the same).
  OWNER-VERIFIED ON THE DECK 2026-12-04: "menu works on the deck now" (the registry way).
- TxK PC BETA CAMERA (owner, 2026-12-04: on big webs such as level 9 the claw went off screen; the Vita keeps it on).
  Reproduced from the owner's level 9 state (slot 3, copied to logs\states). The camera code (0x4339eb; game object
  [0x59381c]): camera x = G+0x70 (the claw's x) * P+0xa4, y = G+0x74 * P+0xa8 - 0.2 (the constant at 0x519c10),
  z = G+0x78 + G+0x1848; P = [G+0x944] = one of three static presets 0x52d600 / 0x52d6f8 / 0x52d7f0 (follow 0.7 / 0.8;
  the third 0.7 / 1.1 with -0.4 at +0x9c) - THE SAME VALUES AS THE VITA'S eboot.bin (PCSB00494, unencrypted: three
  blocks, found by the tail 0.4 0.4 0.005 3.0 0.12), so the Vita's framing differs elsewhere (projection / preset
  choice; not traced). Measured (TXKPC_CAMLOG=n logs these every n Presents): level 9 uses 0x52d6f8; with the claw at
  the bottom of the ring (y 0.71) the camera sat 0.34 above it: off screen. y follow 1.0 still lost it; 1.4 keeps it.
  In the upper half the demo's 0.8 shows it (more would push it down). FIX (helper ApplyCamera, each Present): the
  current presets' y fraction = max(theirs, 1.4) while the claw's y > 0, theirs above (the same camera at y = 0, no
  jump); x as made. Menu GAME > Camera: Follow the claw (camera_follow = 1, default) / Original (VR demo). Written only
  where the demo's values (or ours) are; monitor mode only (in VR the helper only forwards). TXKPC_FOLLOW=<y> (test)
  sets the lower-half value. Test presses gained stl / str (the left stick; the d-pad doesn't steer the claw).
  Tested headless on the owner's level 9 state: the claw stays in view along the bottom; Original = the demo's
  values. Not played by hand; other webs not checked.
  VITA CAMERA TRACED (2026-12-04, after a player's "camera too tight, FOV slider?" + level 5 claw off screen):
  eboot.bin text = file 0x10e0 -> 0x81000000 (data file 0x7c610 -> 0x8107c000). The "presets" are per-LEVEL records
  (0xf8 bytes; a table of ~100 pointers at 0x810c49ec; Vita web object +4 = the record, PC G+0x944). Vita camera
  0x81036e50: eye = claw (+0x60/64) x record (+0xa4 / +0xa8) + offsets, x scale -> +0x7ec0..c8; target = eye x
  (+0xac / +0xb0); fov = +0x7cb4 x pi/4, near 0.1, far 20 (0x81037250); look-at up (0,-1,0), target z +6
  (0x81037312) - ALL AS THE PC, EXCEPT the PC's "eye y - 0.2" (0x433a52: fsub [0x519c10] at 0x433a58, 6 bytes; the
  target inherits it) - not in the Vita. That is the level 9 gap: 0.71 x 0.8 - 0.2 = 0.37, 0.34 off the claw.
  Test TXKPC_TEST_VITACAM=1 NOPs it: level 1 bottom lane fully on screen (demo camera cuts it), camera_follow 0;
  sheet logs\txkvr\vc_sheet.png. Even then the claw's edge is ~3-4% from the bottom (under the 5% asked).
  PC passes: projection 0x43bc10(fov G+0x6f90 x 45 deg, aspect, 0.1, 20; output in esi) at 0x433db5 / 0x435af9 ...;
  look-at 0x47cb00 (stdcall, renderer, eye, target, up) at 0x433f0c (background), 0x4340fc (PLAYFIELD, target z =
  eye z + 6); 0x434e0f its own. All take eye G+0x71a0.. and target (caller ebp-0xec / -0xe8) computed before the
  call at 0x433c57 - the place to move the camera. G+0x70 is a follow point, not the drawn claw (fit rms 0.08);
  candidates for the drawn claw by correlation: G+0x7234 (x), G+0x7224 / 0x723c (y), 0x7204..721c.
  Test switches added: TXKPC_TEST_LOAD=<present> (load the slot), TXKPC_LOOKLOG=1, TXKPC_TEST_PAN=dx,dy,zoom.
  The owner's level 9 state no longer loads in logs\txxx... (heap 4 words longer at start-up; not found why).
  BUILT (2026-12-04, helper ApplyCamera / HookEyeMat): menu GAME > Camera "PS Vita" (camera_follow = 1, default; the
  fsub NOPed, put back for "Original (VR demo)", live) + "Field of view" 45 (as made) .. 70 (setting fov). v1.5.0's
  1.4 follow tweak dropped (FixFollow puts 1.4 back to the record's value: old save states). The FOV that counts in
  monitor mode is NOT the game's per-pass projection (0x43bc10 hooks: no change on screen) but the desktop "eye"
  0x47ed40 (calls 0x433c57, 0x435964; [0] / [5] divided by k). Screens narrower than 16:9 keep the Vita's 16:9 width
  (Deck 1280x800: 45 -> 49.4 deg vertical). The HUD texts are in the 3D scene and shrink with a wider FOV. Tested
  headless at 16:9 and TXKPC_TEST_DESKTOP=1280x800 (logs\txkvr\h_sheet.png, menu2). Monitor mode only (VR untouched).
  CLAW MARGIN (2026-12-04, helper KeepClawInView, setting claw_margin 5 (default) / 10 / 0 = off, menu GAME > "Keep
  the claw in view"): the playfield is drawn through eye proj x eye view (0x47ed40 outputs, after our FOV) x the
  playfield look-at (0x4340fc -> 0x47cb00: eye G+0x71a0..a8, target = eye x record +0xac / +0xb0 at z = G+0x78 +
  G+0x1848 + 6, up (0,-1,0)) - logged and checked: rim points land on the drawn web exactly
  (logs\txkvr\pf_overlay.png). G+0x70 is only a follow point (the old fits rms 0.08 came from it + blob centroids).
  The claw: rim vertex table G+0x960 (3 doubles each, vertex count = [record]), position = [G+0x680]+0x20 (double,
  vertex + fraction). Its drawn size, fitted on 60 shots (both cameras): 1.18 x the rim distance from the webs
  centre outward, arms 20% of a lane past each edge (kClawOut 1.2, kClawSpread 0.2). Each game frame (the 0x433c57
  hook) the span is projected; if outside the inner 1 - 2 x margin, eye + target shift sideways together by just
  enough (Newton steps). Redrawn frames that skip the games eye code still hold our shift: g_shift takes it out.
  Checked by the drawn claws yellow pixels in every shot (scratchpad edgecheck): Original camera without margin
  reaches 0.994 (cut off); with 5% max 0.833 (Deck 1280x800 0.872), PS Vita 10% max 0.761 - never over the line.
  On level 1 with the PS Vita camera at 45 deg the claw never gets within 5% (max ~0.78), so 5% only acts on big
  webs / the demo camera / narrow screens. Test log: TXKPC_CLAWLOG=1 (each 100th Present: span, shift, centre).
  Not tested: level 5 itself (no loadable state), jumps (the claw leaves the rim; not modelled), feel by hand.
  SOFTER (owner: "a marked switch in modes when we move the camera directly"): the camera eases in from kSoftZone
  0.2 inside the line (the claw squeezed towards it by lim_in + k tanh(x / k)) and the shift glides (kGlide 0.35 s,
  by the clock; back to none when play stops). Owner on level 5: "the lag feels right", the claw stayed on screen
  "just at the edge of it" (the glide lets a fast swing past the line for a moment). Owner: level 5 is the test for
  this, level 1 runs are pointless (the claw hardly reaches the margin there).
  HUD (owner: "quite far into the centre ... moves in with FOV changes; always eg 15% from the edge"): the score /
  lives / PURE MODE / LEVEL texts are a pass of their own (0x434a60 writes its view to the pass block +0x918, its
  projection 0x43bc10 called at 0x434abb, texts from 0x434b05 at fixed positions, e.g. "LEVEL %d" 0x434be1) but go
  through the desktop eye, so our FOV shrank them. HookHudProj (on 0x434abb) scales that views x / y rows by the
  eyes FOV factor (undone) x a spread: as made at 45 deg 16:9 the lives boxes are 17.2% in (x 0.656), PURE MODE /
  LEVEL 16% (y 0.68); x 0.656 x (16/9) / aspect on narrower screens. Setting hud_edge 15 / 10 (default, owner) / 5 / 0 = as
  made (GAME > "Score and lives"); the texts grow with the spread (1.07 / 1.03 at 15%). Checked at 45, 70 and
  HOLD = THE GAME'S LT, NOT LB (owner: "LT is now acting like Start"): the demo's button map 0x406230 makes XInput
  LB (0x100) a second Start (0x2000, as Start 0x10); its hold (the Vita's L) is LT past half -> bit 0x10 (0x40647a;
  RT -> 0x20 jump). Our Hold now sends bLeftTrigger 255. (The title-screen test of LB "opened level select" = Start.)
  FOV ON THE D-PAD (owner, 2026-12-04): in play (InPlayNow = the claw margin's test) d-pad up / down (and the move
  up / down keys) step the FOV 5 deg, 35 .. 80, toast; kept from the game then. Owner tested by hand: "worked well".
  70 on 1280x800 (logs\txkvr\hud2_sheet.png): on the 15% box each time. Enemy labels (SHOOT ME) and hints stay in
  the scene (they belong to it).
- SAVE STATES AND THE FOLDER PATH: the owner's level 9 state was refused in logs\txkvr ("laid the heap out
  differently", 4 words): the game keeps its folder path on the heap, so a state loads only in a game copy whose data
  folder path is as long as the saving one's (test: logs\txxxxxxxxxxxxxxxxxxxxxxxxxxx = as long as
  C:\JohnGames\TempestCollection\userdata\txk_pc). So states made on the PC won't load on the Deck (Z:\home\deck\...)
  and the reverse - refused with a message, no harm. Not fixed.
- TxK PC BETA UNDER STEAM INPUT (owner, 2026-12-04, Steam Controller through the Steam shortcut): Back opened our menu
  AND the game's options; LB acted as the demo's own LB (not our binding). The helper log had the right buttons (it
  reads the system XInput: Steam's virtual pad), but our exported XInputGetState counted 1 call in 4658 frames (2000
  by frame ~2230 without Steam): Steam's overlay diverts XInputGetState in every XInput DLL of the game - ours
  included - to its pad, so the game read the raw pad. FIX: the game's import (XINPUT1_3 by ORDINAL #2 - FindImport
  now matches "#n") points at GameGetState, an internal function, not at the export; KeepImport sets it back every
  Present if anything rewrites it. Tests: TXKPC_TEST_STEAM_DETOUR=1 diverts our export to the raw pad from Present
  300 (as Steam does after the first call); TXKPC_TEST_OLD_IMPORT=1 leaves the import on the export (= the bug:
  reproduced, Back -> our menu + TxK Options, LB -> level select). Fixed: Back = our menu only, LB = TxK Options.
  OWNER-VERIFIED 2026-12-04 under Steam (Steam Controller): "it works"; the log counted 2000 calls by frame 2116.
  Every game run through Steam Input had this (not new).
- TxK PC BETA: SFX VOLUME (owner's bug report, 2026-12-11: "the SFX slider doesn't change the volume at all; only Music
  does"). A DEMO BUG, not ours: Options > MUSIC/FX VOLUME stores FX in 0x57627c and Music in 0x576278 (0 .. 2 =
  0 .. 200%, 20% a step; both 1.0 at boot, 0x40121c), but only the music channel ([sound obj+0x4d8]: 0x4014d5,
  0x477272, 0x480b27 / 0x480bc3) reads its level; the two effect players (0x476da0, 0x476e70 - all ~50 game callers
  pass volume 1.0) call setVolume (import 0x4d23c0) at 0x476e37 / 0x476f22 with the effect's own volume only, and
  0x57627c is read nowhere else (only written + saved). Same bytes in TxK-DK2 / TxK-Desktop(.fixed) /
  TxK-Stereo-Capture. FIX (helper PatchSfxVolume, monitor + VR pads, rebased if the exe isn't at 0x400000): those two
  `call [0x4d23c0]` read our pointer -> SfxSetVolume = setVolume(ch, v x FX level, clamped 0..2), through the import
  slot at each call (arena.h's hook stays in). Log: "SFX volume: 2 of 2 ..." + the first 3 calls and each level
  change. Tested (TXKPC_TEST lb, right x3, a, left/right): the fader's own preview blip went 0.80 .. 0.00, 1.20 ..
  2.00 .. 1.00; effects in play at 1.00. Not listened to by hand. Side note: the game's saving of these levels across
  sessions looked inconsistent in force-closed test runs (not looked into).
- TxK PC BETA: MUSIC AFTER A LOAD (owner, 2026-12-04: "when we load a save, the music keeps playing unbroken ...
  levels are playing the wrong music"). TXKPC_SNDLOG=1 logs the music's FMOD calls + every 600 Presents the channels
  heard. The game plays each track as a looping stream (createStream mode 0x0a); at a track change it pauses the old
  channel, releases the stream (held back by the arena), makes the next stream and plays it. It has no Channel::stop.
  Tracks don't change every level (levels 1 and 2 share SpaceisEverything.ogg; the title is youlikeitFinal.ogg; a quit
  to the title keeps the level's track - also without a load). A load put back the game's channel handle, but the
  channel playing was the loading session's, which nothing pointed at: it played on until... never (the game only
  pauses the handle it holds), and the saved track never started. FIX (state file: a MusicRec after the objects -
  optional, older states load as before): save = the last music channel's handle, stream, position (ms), volume,
  paused; load = this session's music channels paused, the saved stream (mapped by name; one the load makes is now
  looping, mode 0x0a) played on a new channel at the saved position, the saved handle mapped to it. Channel handles
  are small values (007C0005): mapped like pointers (a heap word with that value elsewhere would change too; none seen).
  Tested: save in level 1 -> load at the title (title music paused, level 1's track from 134 s; level 2 played on with
  it, as without a load); save at the title -> load mid-game (handle 007E0005 -> 007E0009), Start: the game paused
  007E0009 and played level 1's track - one track heard throughout. Owner's states from before: need saving again.
- PLAYER NAME ON THE HIGH SCORES (2026-12-05; owner: the PC beta has the same "last-logged" as the Vita had). The
  demo's boards are the Vita's (save Game\debug_savedata.dat: "TXKDATA", 3 x 0x134 boards "SCOREL0" + name + 10
  rows {score, rank, name[20]}). A new row's name = the score object's (ptr at 0x593784, made at 0x404730), name at
  +0x28, set to "last-logged" at 0x409a93 and never changed; the insert 0x409640 (called 0x409d42) strcpy's it. The
  loaded save: [0x593830] + 0x8a4 boards (+0x1130 = 1 while read / written; 0x409e6a waits on it); the boards' copy
  shown: score object +0x8c, 10 x 0x11 (0x409920). Helper ApplyPlayerName (each Present, monitor mode, only with
  player_name set; guard: "last-logged" at 0x50cbe8): writes the name into the object and renames rows named
  "last-logged" or high_score_name (the previous name; moved on once the boards were seen) in memory - the game
  writes them with its next save. Menu GAME > "Player name (high scores)" (menu Text item; keyboard typing: WM_CHAR /
  Backspace / Home / End fed to menu::HandleEvent from RunMenu's message loop). Same layout in TxK-Desktop.exe.
  Verified (logs\txkvr, a copy of the play-folder save, player_name = Tester): Options > High Scores, Classic
  "1. Tester 44400" (was last-logged). Owner, 2026-12-05 (play folder): "it works, new score saved under my name".
- LEVEL SELECT: 0 LIVES PAST LEVEL 3 (2026-12-05; a player: Classic "START BONUS 0 - BEGIN WITH 0 LIVES" on most
  levels, lives not shown / 1-ups lost; owner saw it too). The demo's own bug, not the helper's. Per-level "restart
  best" tables (shared by all modes): game +0x73a0 start bonus, +0x7530 lives - 1 (-1 = not reached), +0x76c0 (10s);
  copied from / to the save at [0x593830] + 0xc40 / 0xdd0 / 0xf60 (file 0x3a4 / 0x534 / 0x6c4, 100 ints each) by
  0x438400 / 0x438470. A game starts with lives = +0x7530[level] (0x4314cc): -1 on an unreached level. The select's
  limit +0x738c (selection clamped at 0x436d4f) is counted at 0x4385f0 (stops ON the first unreached level), then
  the demo stores 17 over it (0x438621; Frogacuda's mod keeps it, his 0x11 -> 0x63 changes are the game-end level).
  Helper PatchLevelSelect: that store -> dec [esi+738c] + NOPs (each Present, only over the demo's bytes). Owner's
  save (levels 1-3 reached; level 10 had bonus 43250 with lives -1 from a broken start): select stops at level 3,
  a Classic game there shows 3 lives. Owner chose "like the real game" over keeping 1-17 open with 3 lives.
- TxK PC BETA VR ON THE DECK (owner, 2026-12-04: PC BETA VR offered on the Deck, not on the PC). The PC has no
  OpenXR runtime (the registry value is empty): right. Under Proton the registry names Proton's wineopenxr in every
  prefix (I think), which only passes VR on to a Linux OpenXR runtime. So under Wine the launcher also wants the
  Linux side's active_runtime.json (XDG_CONFIG_HOME, WINEHOMEDIR / USER home .config/openxr/1, /etc/xdg/openxr/1,
  through Z:). Tests: LAUNCHER_FAKE_OPENXR=reg (only the registry pretended) + LAUNCHER_FAKE_WINE=1 -> no VR;
  + LAUNCHER_FAKE_OPENXR_LINUX=<a folder with .config/openxr/1/active_runtime.json> -> VR. Not checked on the Deck.
- First look (owner's PC, 4K): intro + title "TxK V1.06 - ENTER THE GROOVE TUBE" at 120 fps, ~3% CPU, 105 MB.
  Not tested yet: playing with a pad (XInput slot 1 only), VR (no headset here), the Deck / Proton, the demo's needs (legacy DirectX
  runtime, VC++ x86 + x64) on a clean PC. Screen captures need a DPI-aware process (else a 1920x1080 corner of 4K).

### TxK performance: surface sync off, picture on the GPU (2026-12-03; a player: too slow from level 54 "Lucky")
- Measured with `txk.exe --perf=f.csv` (per frame: retro_run, GPU wait (glFinish), readback copy, upload + present,
  new picture by hash; process CPU time at the end). Summary: python -I tools/txk_perfsum.py f.csv [...] (per 600 frames).
- Reaching Lucky: a save copy in logs\ with every level unlocked (gilesdata.bin: 0x3a4 = 100 start scores, 0x534 =
  100 start-lives words, -1 = locked), then at the level select `--poke=1400:810ECE60:34000000 --press=1450:right:4`
  (810ECE60 = selected level - 1; the poke alone leaves the name / web stale, the right press refreshes them) and
  `--press=1650:b` starts it. Holding right does not repeat; taps only count once the tunnel has stopped moving.
- Findings (RTX 5070 Ti, Lucky, OpenGL): with the GL context the core translates the game's draws on OUR thread
  inside retro_run (process_batches); Vulkan has its own render thread. 1x: retro_run ~2 ms, fine everywhere, even on
  2 cores. 4x: retro_run 11.4 ms = ~6.5 ms in the core + 3.5 ms our glReadPixels + flip, then the window uploaded the
  33 MB again (~3.8 ms): in a window 34-197 of every 600 frames went over 16.7 ms on this PC.
- The core's 6.5 ms = Surface Sync (copying each frame back to the Vita's memory). The fork keeps it ON by default
  (vita3k_disable_surface_sync = disabled), standalone Vita3K has it off; TxK does not need it (pictures identical).
  txk now sets vita3k_disable_surface_sync = enabled (settings file key overrides).
- present = direct (default; `present = copy` = the old path): the window is an SDL OpenGL renderer whose context
  shares the core's (SDL_GL_SHARE_WITH_CURRENT_CONTEXT with lr::MakeContextCurrent, double-buffered, ALPHA_SIZE 0 -
  the game's alpha is mostly 0 and a window framebuffer with alpha showed white in captures). lr::BlitTo blits the
  core's FBO, flipped, into the SDL texture's GL name on the GPU, glFlush; no readback (lr::SetCpuReadback(false);
  window --shot calls lr::ReadBack). No added latency. Headless keeps the readback.
- Result, window, Lucky 4x: retro_run 11-14 ms -> 0.25 ms, frames over budget 34-197 / 600 -> 0, process CPU
  86 s -> 63 s for the run. Smoke test 10 / 10. Not yet tried: the Deck (Proton's GL; fallback present = copy), a
  resolution change from the menu in the window (texture is remade on a size change).
- Vulkan for the core: HELD (2026-12-03). Its gain is the GPU translation on its own render thread, but after the
  above that costs ~0.25-0.4 ms a frame here (Lucky, 4x); the rest is the guest CPU (JIT threads, same with Vulkan)
  and GPU fill (resolution). Process ~0.9 core on average; Lucky held 60 on 2 cores. Host work would be large (device
  via the core's negotiation create_device, one queue shared by the core's render thread and SDL's Vulkan renderer,
  image sync, a headless readback). Revisit only if a player's report points at it.
- "N shaders compiled" notice at every boot: OpenGL caches only the translated GLSL (system\vita3k\cache\shaders\
  PCSB00494\eboot.bin), so the 6 programs compile again each start (~0.2 s; the driver keeps its own binary cache).
  txk turns the notice off (vita3k_compile_overlay = disabled; the settings key overrides).
- PLAN idea, only if measurements ever say the GPU translation is it: native TxK renderer on the emulated game (as
  T2K), Ghidra for the game's object lists.

### TxK buttons and prompts (2026-11-17)
- Owner's layout (T4K-like): A Cross, B Circle, X Square, Y Triangle, LB = Select (title options, level-select mode,
  pause quit), LT = L (hold + wiggle the claw), RT = R (jump), RB free, Back = our menu. txk_menu.cpp defaults (no
  bind_ lines in the owner's settings, so the defaults apply).
- The game's prompts are plain strings in eboot.bin's data (loaded as is around 0x81075000..0x810BB000); txk_main.cpp
  PatchPrompts rewrites them in guest memory through the core's new llama_vita_write (third_party/vita3k-libretro,
  branch llamasoft-vita): SELECT -> LB (3 exact strings), level select's '&' (title font's Cross) -> A, and in every
  text containing "button" the menu-font symbols 0x84 Cross A, 0x85 Circle B, 0x82 Triangle Y, 0x83 Square X,
  0x88 / 0x89 L / R -> LT / RT (a ~9xxx colour code dropped where the text would grow); d-pad arrows 0x80 0x81 0x86
  0x87 stay. Every 120 frames until done, again after a restart. Verified headless: title, options, level select.
  Mind: compare guest bytes as uint8_t (signed char missed every symbol string at first).
- Touchscreen (Supertapper = tap; the Vita3K core already reads RETRO_DEVICE_POINTER as the front touchscreen): host
  lr::SetTouch answers one pointer; txk.exe sends the left mouse button mapped onto the drawn picture (touches arrive
  as mouse: SDL's touch-to-mouse, and Proton on the Deck), not while our menu is open. Headless --touch=F:x,y[:len]
  (0..1 on the picture). Verified: a tap on HIGH SCORES in TxK Options opens it. Deck touch untested.
- Menu CONTROLS > "Button prompts" (2026-11-30, a player's request): Xbox (A B X Y, default) or PlayStation (original)
  = the game's own texts (Cross / Circle symbols, SELECT, L / R) for a PlayStation pad; the buttons stay where they are
  (Select = LB, L / R = LT / RT). Applies at once: PatchPrompts keeps each text's original bytes and PromptsChanged
  writes them back (back to Xbox = rewrite again from the next try). Test switch --setopt=F:button_prompts=... Verified
  headless: 36 of 36 texts put back, rewritten again after switching back; a start in PlayStation mode shows
  "PRESS SELECT FOR OPTIONS". (Mind: a menu item after p.Binds() lands inside its folded "Buttons" section.)

### TxK prompts follow the bindings; junk score rows; renames (2026-12-02; a player's report on v1.4.0)
- Report (DS4, PlayStation prompts): "Options = X, options on L1, the L / R prompts unclear, L1 / R1 don't work".
  As designed (Share = our menu, Options = Start, Select on L1, L / R on L2 / R2), but PlayStation mode showed the
  Vita's SELECT / L / R. Now PatchPrompts names the pad button each Vita button is bound to (txk_menu::PadButtonFor):
  Xbox A B X Y LB RB LT RT, PlayStation the face symbols + L1 / R1 / L2 / R2 (title font: '&' / words); an unbound
  Vita button keeps its symbol. PromptKey (mode + bindings) changing puts the originals back and patches at the next
  frame (g_patch_now). Test switch --setopt=F:bind_<button>=<fn>. Verified: Xbox 32 texts, PlayStation 8 texts
  ("L2 button, Pure, R2 button", "PRESS L1 FOR OPTIONS"), bind_rb=r -> R1, mid-run switches put back 36 / 11.
- Report: "a new Classic entry under my name with a ridiculously high score; my Pure score is named 'Player'".
  1) Online, TxK calls sceNpScoreGetRankingByNpId at boot; the core's UNIMPLEMENTED stub returned 0 without writing
  the result, and the game copied its uninitialised buffer into the boards (saved after a Game Over): measured from a
  clean pre-1.4 save, every board got "10. <name> -16770248" (shown "has no score"); the smoke save had "1. Player
  1006632960" on all three. Core fix (patch 0007): the score server calls (rankings, board info, game data, record)
  return SCE_NP_COMMUNITY_SERVER_ERROR_SERVICE_UNAVAILABLE -> no rows written; local saving still works (Game Over
  with 2200 saved as "3. Tester"). 2) The game renames only "last-logged" rows to the PSN name at boot, so v1.4.0's
  first boot (default "Player") fixed old scores as "Player" for good.
- Board format (gilesdata.bin, same in guest memory): "TXKDATA\0", then Classic / Pure / Survival at 8 + n * 0x134:
  "SCOREL0\0", 20-byte PSN ID, 10 rows of 0x1c {s32 score, u32 rank, SceNpOnlineId (16 chars, NUL, 3 spare)}.
- txk.exe SyncBoards (before the core loads and before every restart): FixBoards drops rows with no name or a score
  < 0 or >= 100,000,000 (junk: floats / pointers), moves the rest up, renumbers; when player_name differs from
  high_score_name (missing = "Player", v1.4.0's default) renames those rows; first change backs the save up to
  userdata\txk_scores_backup\. Default player_name is now empty = not "online" (VITA3K_NP_ONLINE=0): boards say
  "last-logged" as before v1.4.0; the menu shows "Not set". Verified on a copy of the play-folder save: junk rows gone,
  Pure "1. Tester 359950 / 2. Tester 23050". Tools: scratchpad rows.py (decode boards from a save or --memdump).

### TxK player name on the high scores (2026-11-30; a player's report: the board says "last-logged")
- "last-logged" is TxK's own placeholder (eboot data, beside the default names): the game has no name entry; its only
  name source is sceNpManagerGetNpId (the PSN ID; NID search of eboot.bin: no sceAppUtilSystemParam / IME imports).
  It asks for it only when the NP service-state callback says ONLINE (3). Vita3K said SIGNED_OUT, or SIGNED_IN with
  vita3k_psn_signed_in, so never. Found with a probe in the core (log every GetNpId; ONLINE on an env switch).
- Core (branch llamasoft-vita): VITA3K_NP_ONLINE=1 (process environment, like VITA3K_AUTO_OK_DIALOG) -> signed in
  reports ONLINE (sceNpCheckCallback + sceNpGetServiceState); export llama_vita_set_user_name renames the running
  account (libretro_accounts_set_running_name: kept until libretro_accounts_start, applied after account_name.txt;
  saved in ux0 user.xml + system\vita3k\account_name.txt); GetNpId logs the name it gives.
- txk.exe: vita3k_psn_signed_in=enabled + VITA3K_NP_ONLINE=1 by default; setting player_name (default "Player") sent
  after the core loads (SetPlayerName) and again from the menu: GAME > "Player name (high scores)" = the shared menu's
  new Text item (menu.h Page::Text: pad Up / Down letters, Left / Right move, Y deletes, keyboard typing through
  menu::HandleEvent; A / Enter saves, B / Esc cancels; test hook MENU_EDIT=N). The game reads the name at boot:
  "Restart the game" applies a new one (verified: GetNpId again after --reset).
- Where it shows: Options > HIGH SCORES, "My Score" tab: "10. <name> has no score" (the online rank placeholder,
  sceNpScore* unimplemented) and the local Top 10 entries. Saves (gilesdata.bin) keep one record per board:
  "SCOREL0", "last-logged", ..., then rank / name / score. A game's score is saved only after Game Over is
  dismissed with a button. Verified (logs\names\ud_final2): Pure Top 10 "1. Tester 4600". With "online" the game
  played, saved and its "Y goes online" view (empty global board) backs out normally. Scores saved before keep
  "last-logged".
- Test switch txk.exe --poke=F:<addr>:<hex> (guest memory write). Scripted play to Game Over:
  scratchpad play.py pattern (Start 950, Cross 1150-1600, Cross + stick sweeps from 1700, stop ~2900, buttons after).

### TxK point sprites (2026-11-24; core commit "Point sprites at the game's size")
- Owner: particles tiny at higher resolutions. Real cause: Vita3K's GL renderer never enabled GL_PROGRAM_POINT_SIZE
  and only synced the point width on change, so every point (TxK's particles, power-ups, scores, a background
  starfield) was 1 px at ANY resolution - effects were missing, not minimalist (owner: "so much better"). Now the
  shader PSIZE is used, x a new vertex uniform res_multiplier (shader cache v16). A first fix that only scaled PSIZE
  changed nothing: measure first (a draw census by primitive / polygon mode / GL state found it in one run).

### TxK as a PSN package (2026-11-27; a player's report: "TxK doesn't work with PKG files")
- The Vita3K core runs / installs a .pkg handed to it as the game, but only with the title's licence (zRIF) beside it
  (find_pkg_license in vita3k/libretro/libretro_installer.cpp: <pkg name>.zrif / .zRIF / .txt, <pkg name>.rif,
  work.bin or <content id>.rif with a matching content ID, a 512-byte .bin with it, or the only such .bin) or already
  installed (system\vita3k\ux0\license\<title>\<content id>.rif). Our programs only looked for an unpacked PCS* folder.
- src/vita_pkg.h (shared): FindTxK (magic 7F 'PKG', type 2, title PCSB00494 / PCSE00397 or a content ID with TXK),
  FindLicence mirroring the core's rules + ours: a single .zrif of any name beside the package (No-Intro names are
  64 random letters) is copied to <pkg name>.zrif, re-copied when it changes. txk.exe FindGame: a folder first, else
  the package; no licence -> a message box naming the file. Launcher: status "licence needed" + what to add.
- Tested (logs\txkpkg, logs\txkroot): the owner's No-Intro TxK (USA) package (UP4461-PCSE00397_00-LLAMASOFTTXK0001,
  zip in Downloads) is found, a fake .zrif reaches the core ("cannot mount the PFS (a wrong license?)"), the launcher's
  messages. NOT tested: play with a real licence (none here), so not PatchPrompts on the USA build either (its prompt
  strings may sit elsewhere).

## Tempest 2000

### Native T2K study (started 2026-11-27; PLAN.md "Ideas from Frogacuda's native T3K" item 3)
Question: can Frogacuda's T3K method (keep the memory layout, port function by function, prove each against the
emulator) work for T2K? First answer: YES for the 68K game logic - the first ported routine matched on every call.
- SYMBOLS: the owner's ROM is mwenge's rebuilt cartridge byte for byte (md5 602bc995..., his Makefile's check), and
  all 16,668 code lines of reference/tempest2k/symout/yak.lst match the ROM (relocated longs allowed for). So every
  label / variable in yak.s has its real address: text $802000 (ROM), data $4000, bss $EFA8 (RAM; checked against
  the ROM's own operands: sync $E366, modnum $EA06). tools/t2k_symbols.py: `name ...` (look up), `--out f` (sorted
  map, 3,106 symbols), `--header src/t2k_native/t2k_symbols.h` (constexpr addresses, generated), `--callers label`
  (the return address after every bsr / jsr, with the ROM word there - the trap's expected word). REMASTER.md's
  hand-mapped addresses predate this: use the map from now on.
- What would have to become native: the 68K logic (yak.s: 16.7k code lines, 1,961 labels, ~2,400 if all data is
  counted; the source is commented, unlike T3K's MPE code which Frogacuda had to reverse); the GPU draw modes
  (mostly native already: remaster.cpp); the Object Processor / blitter 2D (HUD screen3, fonts, logos - still
  emulated); the SOUND: tunes are ProTracker .mod files (src/sounds) + samples, played by the Imagitec synth, which is
  only a binary (src/dat/moomoo.dat: its 68K entry points INIT_SOUND $4040 / NT_VBL $4046 + the DSP code it
  uploads, "Copyright 1993 Imagitec Design"). Sound is the one part with no source: a mod player would sound
  different; keeping the DSP emulated for sound only is the hybrid answer.
- THE ORACLE (src/t2k_native/): t2k.exe --oracle=collie [--headless]. Trap at the routine's entry: snapshot main RAM,
  run the C++ port on the entry state (jag_mem.h: reads the machine, keeps its writes aside; 68K word / byte register
  rules). Trap after each call site (stack must be entry + 4): compare d0-d7 / a0-a7, the Z flag (core: new
  M68KHostGetCCR) and all 2 MB of RAM (skipping the stack below the entry a7). Summary + which paths ran at exit.
- Hardware writes into RAM: the Object Processor writes back into its lists (list1 / list2, zerend..blist $EAAA-
  $EF92) while it displays - seen as list1+31 / +36 changing during a collie call. Counted as "foreign", not misses.
- RESULT, collie + rannum ($80C604, ~60 instructions, 15 call sites; src/t2k_native/collie.cpp): identical on all
  ~45,000 calls checked - attract demo 20,000 frames (7,712 calls), play / cheatplay / prebonus / duelplay states
  3,000 frames each with fire held. Paths reached: miss, hit (bullet stopped), hit in head to head. NOT reached yet:
  zappit inside collie (the enemies call zappit themselves first when the Superzapper runs), spike spatter
  (xle / dxle / rannum: needs spikes = later levels and solid mode).
- Press names for tests: a = Jag A (Superzapper), b = Jag B (fire), y = Jag C (jump).
- LIVE SWAP DONE 2026-11-28 (owner: "keep studying first"): t2k.exe --native=collie - the trap runs the port on the
  live memory, writes its results, sets d0-d7 / a0-a6 and Z (core: new M68KHostSetCCR) and skips the routine (an rts
  runs instead, so a7 is left alone). Whole runs compared by --ramhash=file (headless: one FNV hash of main RAM per
  frame; the game's stack below the live a7 counts as zeros - the emulated routine leaves its return addresses there,
  the port doesn't) and --ramdump=F:file + tools/t2k_ramdiff.py (names each differing byte from the symbol map).
  tools/t2k_native_compare.sh <routine> runs the 5 cases. Plain runs are deterministic (two runs = same hashes).
  RESULT: attract 12,000 frames, play / cheatplay / prebonus 3,000 each: EVERY frame identical (~22,000 calls by the
  port). duelplay: 30 of 3,000 frames differ, each time only run_objects' progress at the frame boundary (diag
  breadcrumbs 3 vs 4, diag+12, the next-object pointer it keeps on the stack) - in head to head run_objects is still
  running when the frame ends, and the port costs no 68K cycles, so the native run is one object further. Back in
  step after every one, final frames identical. LESSON: the port is faster than the 68K, so a hybrid shifts timing
  (where the main loop is at the VBL); compare game state at a point where the loop is idle, not mid-loop. A faithful
  hybrid would have to charge the routine's cycles; a fully native T2K wouldn't care.
- TOOLS ADDED 2026-11-28 (owner's go):
  REBUILD FROM SOURCE: mwenge's rmac fork (github.com/mwenge/rmac) + rln (tiddly.mooo.com:5000/rln/rln.git) cloned
  and built in reference/tempest2k (git-ignored) with third_party/strawberry's gcc (`gmake CC=gcc` in each).
  tools/t2k_build_rom.py runs his Makefile's steps and makes the cartridge itself (his utils/filefix.exe is a 16-bit
  DOS program, which 64-bit Windows can't run; the cartridge = src/incbin/romheader.bin + the .text section of
  t2000.abs). Unchanged source -> t2000.abs md5 44e71799... and t2k.rom = the owner's cartridge BYTE FOR BYTE. So we
  can now assemble changed T2K source (markers, experiments) - note code added in the middle moves every later
  address (regenerate t2k_symbols.h, or put additions at the end / in place of same-size code).
  MANUAL: reference/jaguar/SoftRef_V10_ext.pdf (Stephen Moss's extended Jaguar Software Reference Manual, 2021,
  107 pages, text searchable; copy of the owner's download) - the authority for the OP / blitter / GPU / DSP.
  CALL GRAPH: tools/t2k_callgraph.py [--tree label | --who label] from yak.lst. A routine = a text label that is
  called, listed in a table or has its address taken, plus code after an rts that other routines branch into
  (rrts & co.). Edges: call, jump (shared tails), ref (address taken / tables: the indirect calls), mode (a routine
  stored into a global such as routine / demo_routine / fx: listed, NOT followed - else every tree is the whole
  game). Pitfall fixed on the way: words inside strings ("practice over" linked to the routine over).
  NUMBERS: 559 routines, 60.7 KB of 68K code (+25 KB of tables in the text section); 103 routines (23.8 KB) name a
  hardware register. GAME LOGIC run_objects (every object's movement, via run_vex): 16.3 KB, 193 routines, NONE
  touch hardware. DRAWING draw_objects: 12.0 KB, 130 routines, 46 hardware (GPU / blitter - mostly replaced by our
  remaster already). Frame (VBL) 2.2 KB / 21. run_flipper's tree 3.0 KB / 44 routines (= ~11x collie's 266 B / 6).
  SOUND: 15 routines call the Imagitec driver's jump table ($4040-$409A); gameplay only through fox (80 B, the
  sound-effect wrapper) - the one seam between game logic and sound. 222 entry points run through stored pointers
  (the main loop and VBL dispatch through routine / demo_routine / mainloop_routine), so whole-game reachability
  isn't static: read the structure from the entry trees (python -I tools/t2k_callgraph.py).
- THE FLIPPER PORTED 2026-11-28 (src/t2k_native/flipper.cpp, 771 lines; run_flipper's whole tree, 3.0 KB of 68K
  in 44 routines: rail / flipto / stopped modes, flip_set & co., clan / gotu / h2h, alienfire, fkillme -> doscore /
  do_oneup / killme, insertobject / MoveLink; collie / zappit / rannum shared from collie.cpp). Written in one pass,
  line for line; the only bugs found were in the harness, none in the port.
  ORACLE REWORKED for it: the port now runs at the RETURN on the entry snapshot (Mem.base = the 2 MB RAM snapshot,
  Mem.rom = the live cartridge window - the first try read ROM tables past the snapshot's end and crashed). SOUND:
  fox's jsr PLAYFX2 stays emulated - traps at $810EDC / $810EE0 record each call's registers before / after and
  the RAM the driver changed (minus the OP lists, which the display rewrites meanwhile: that caused 2 false
  mismatches); the port's External(PLAYFX2) checks the same registers and replays the result. Calls the VBL (Frame)
  interrupted are skipped. Coverage: each ported routine calls Cover("name"); the report lists what ran.
  RESULT (oracle, registers + all RAM + every sound call): attract 20,000 frames, play / cheatplay / prebonus /
  duelplay 4,000 each: 39,737 calls, ALL identical, 443 sound calls replayed. Extra life forced (score poked to
  19,990: --poke=1:C970:0000 --poke=1:C972:0001 --poke=1:C974:0909 --poke=1:C976:0900): identical. Every path ran
  except topulsar (a tanker's flipper turning pulsar, later levels) and the 2-player-simultaneous flip choice (no
  such state yet).
  LIVE (--native=run_flipper; a call that plays a sound goes back to the emulator): attract / play / cheatplay /
  prebonus identical on every frame (~24,600 flipper updates by the port); duelplay 46 of 3,000 frames differ,
  only run_objects' progress at the frame boundary (diag, a stack byte), final frame identical - as with collie.
  EFFORT: the flipper (about 11x collie) took one working session including the harness changes; the port itself
  was straightforward because yak.s is commented and the method catches everything. All game logic (run_objects,
  16.3 KB) is ~5.4x the flipper, less in practice since trees share routines (collie, fox, doscore, insertobject
  ...).
- DIRECTION (owner, 2026-11-28): native T2K is FOR 120 Hz logic, less lag and better performance everywhere ("T2K
  can't keep 90fps on Deck - for a 30 year old game there's a lot we can improve"). Keep studying and building; if
  it ends up better than the emulated version, it replaces it.
- WHERE THE TIME GOES (2026-11-28): T2K_CHIPPERF=1 makes host.cpp answer the core's perf interface (libretro env
  28); Virtual Jaguar then times each chip and prints totals at exit (to stderr and T2K_PERF_FILE). Play state,
  3,000 frames, fire held, this PC, per emulated frame:
    remaster on (as played)   1.30 ms: DSP 0.42 (the Imagitec synth), GPU 0.37 + blitter 0.37 (the same time: the
                              GPU runs ONE big blit a frame, nested), 68K 0.19, Object Processor 0.18
    run-ahead 2               3.95 ms (everything x3)
    original picture          4.0 ms: GPU 2.7, blitter 1.5 (the 3D the remaster replaces)
  So the 68K game logic is only ~15% of the emulation. The costs a native T2K removes or shrinks: run-ahead's x3
  (a native state is a RAM copy and the logic re-run is near free), the GPU's leftover per-frame blit, the OP. The
  DSP sound synth is the largest single cost and stays until sound is solved (keep it emulated but run it once per
  frame, not in run-ahead re-runs; or a native mod player).
  DECK MEASUREMENT (asked of the owner): Steam launch options
  `T2K_PERF=1 T2K_CHIPPERF=1 T2K_PERF_FILE=Z:/home/deck/t2kperf.txt %command%`, play a few minutes, quit to the
  launcher (the chip totals are written when t2k.exe exits).
- Next steps: (1) and (2) DONE (above). Was: a LIVE swap (--native=collie): the trap runs the port on the real memory, sets the registers / Z and
  skips the routine (traps::Install's skip + M68KHostSetReg exist; a SetCCR is needed), then check whole runs stay
  identical (RAM hash per frame vs a plain run). (2) Port a whole tree (run_flipper + flipmodes) to see how the
  effort scales. (3) Decide with the owner what a native T2K is FOR (T2K plays very well emulated): logic at 120 Hz
  like T3K's scene clocks, no emulator on the Deck, or nothing worth the cost (a rewrite loses run-ahead / save states
  unless rebuilt).
- Latency (owner asked 2026-11-27: would a port make run-ahead unnecessary?): not by itself - a faithful port keeps
  the game's own delays (pad + logic in the Frame VBL, drawn into the back buffer next frame, shown at the swap after)
  plus our interpolation's. Restructuring could remove them (draw from the state right after the tick; logic at
  120 Hz instead of blending - T2K counts in whole 60 Hz ticks, so every speed / timer needs rescaling, T3K's scene
  clock work). Run-ahead would become CHEAP natively: T2K's logic runs to completion inside each VBL, so between
  frames all state is in RAM (unlike T3K's C++ call stacks) - a state = a RAM copy. Not measured yet: T2K's real
  input -> picture frames (from play.state: press left at F, first frame the claw moves in RAM / on screen).

### Findings
- Game source: readpad/dopad at yak.s ~17428; pad_now bit layout xxApxxBx RLDU741* xxCxxxox 2580369#.
  `roconon` = rotary controller support built into the game.
- Core enhancement db turns True Color and risc idle skip on for Tempest 2000 automatically.

### Stick controls (2026-11-08)
- Core change (branch llamasoft-jaguar): 68K writes to $DFFE00-$DFFEFF land in jagMemSpace (host port; reads
  already came from there). Everything else is done host side in src/t2k.cpp.
- Claw hook: clawcon $80CCCA's first 8 bytes -> jsr $DFFD00 + nop. The stub (hand-assembled in t2k.cpp) does,
  for whichclaw=1 ($EA84) and not auto ($E9B6): claw ptr -> $DFFE10, ticks++ $DFFE14, and if $DFFE00 != 0 it
  sets velocity 20(a6) = $DFFE04 and returns into domove $80CDAC. Install() checks the original bytes first.
- Other addresses: web_x $C986, web_ptab $C988 (web_max+1 XY word pairs; lane i = points i, i+1; centre
  (web_x, 8)), web_max $C990, connect $DB3E (closed web). Claw: 16(a6) pos 16.16 lanes, 20 vel, 24 accel.
- Measured: the claw ticks once per 60 Hz frame; original pad accel = $400/tick up to $6000 (24 ticks to top
  speed) and the claw stops dead on release.
- Modes (userdata\settings.txt, F5 reloads, F2 toggles in the window): lr = deadzone, curve, smoothstep ramp
  from lr_ramp_start to lr_max_speed over lr_ramp_frames, lr_release_frames linear ease-off; aim = stick angle
  -> nearest lane by angle on closed webs (x position on open webs), hysteresis, proportional approach.
  Physical d-pad left/right disables the hook (the game's own pad code runs).
- Tests: --stick=F:x,y[:len], --set=stick_mode=aim, --trace=F0:F1 (pos / v / ticks per frame).
  Verified: lr ramps 0.073 -> 0.45 over 14 frames, 2-frame ease; aim up -> top lane, left -> left lane.
  Open webs are not verified yet.

### TxK spinner / mouse (2026-12-12; owner: "add mouse support to TxK ... PC for sure, vita if we can; the unlocked
option like 4k; customisable buttons for the mouse; mix mouse and pad")
- PC BETA (src\txkpc\txkpc_helper.cpp, "spinner / mouse"): the claw update 0x419f12 adds velocity (claw+0x38) to the
  position in lanes (claw+0x20, double) at 0x41a21f ("fld [ebx+20h] / fadd [ebx+38h] / fstp [ebx+20h]", one place)
  -> call ClawStub (the same, then ClawMouseC(claw): all registers, flags, x87 stack kept) before the game's own
  wrap / stop / lane sound. Stick input = G+0x108 x G+0x1858 (factor, -1 on the webs seen): mouse takes its sign (mouse
  right = stick right, checked: both lower the position). Closed web = [G+0x944]+0xc0 & G+0x182b, wraps at
  [[G+0x944]] points (24 on level 1); open web ends 0 .. [G+0x1854] - 1 (13.99 on level 6's 16 points; the stick
  stops at 14.005 = the same lane 14). 64 counts a lane x setting; travel capped at 3 lanes, spent at <= top speed x
  frame time; Unlocked (mouse_speed = 0) = all at once. Counts dropped after 0.15 s without a claw update.
- Mouse: raw input on a message-only window of our own (thread, RIDEV_INPUTSINK), counted only while a game window
  has the focus (no subclassing). Buttons -> the game's functions (fire zap jump hold x y start options none), ORed
  with the pad's and the keys' in GameState (mouse + pad together). Menu SPINNER / MOUSE: Spinner / mouse (mouse,
  1x), direction (mouse_reverse), Top speed 15..90 / Unlocked (mouse_speed, 45), Mouse 1-5 (mouse_left / _right /
  _middle / _x1 / _x2: fire, jump, zap, nothing, nothing) - in txkpc_settings.txt, live.
- Tests: TXKPC_TEST gained mdx=N (counts, once) and mleft / mright / mmid; TXKPC_MOUSELOG=1 (or any TXKPC_TEST) logs
  the claw (pos, vel, mouse, add, travel, web, factor, stick); TXKPC_TEST_ALL_LEVELS=1 = the demo's 17-level select
  (test data reaches level 1 only; right x5 = level 6, an open web). Scratch runner: TxKLauncher --launch monitor
  --source "TxK VR Demo" --data-dir logs\txm\ud\txk_pc (helper copied into its Game\). Checked: in play ~2000
  presents; 192 counts = 3 lanes at 0.75 a tick (45 lanes/s); closed wrap 0.15 -> 23.41; Unlocked 640 = 10 lanes
  in one tick; open ends; mouse 1 fires (shot); the menu section. A real mouse moved it too (owner's hand, by chance).
  Not tried: a real spinner, jump / zap by mouse in play (same path as fire), warps (the claw update doesn't run
  there: the mouse does nothing in warps / bonus rounds).
- PS VITA (txk.exe, txk_main.cpp MouseClaw; menu txk_menu.cpp SPINNER / MOUSE, same keys in txk_settings.txt): the
  emulated code can't be patched (JIT), so the HOST moves the claw in guest memory after each frame. Traced in the
  eboot (claw update 0x8102b8f8, called via 0x8102d6b4): G = 0x810E4890 (a fixed global; the camera's caller passes
  it), claw = [G+0x1fc0] (0x810E6850), [claw+0x18] = G, position double claw+0x20 from 0.25 (lane = int(pos -
  0.25)), velocity +0x38, state +0xfc (0 / 1 on the web; 6 seen after a death); lanes [[G+0x208c]]; closed
  [G+0x208c]+0xc0 & G+0x2f73 (wrap 0.25 .. lanes + 0.25); open top = float G+0x2f9c - 0.5 (bounces there). Stick
  right lowers the position (peeked: 8 -> 1.4 -> wraps to 22.3); the Vita adds inertia and settles the claw on the
  lane centre (8.0). G+0x1d38 (float) advances every play frame, frozen in pause (memseq diff): moves only then, else
  counts dropped. G+0x7eb4 (incremented in the update) did NOT tick in the dumps - not used. Writes: high word then
  low (the core's llama_vita_write is a memcpy). Relative mouse mode while on + focused (as T2K); mouse buttons ->
  Vita buttons or "Touch the screen" (taps the centre); off (0) = mouse 1 touches where it points, as before. Touch
  now from finger events (SDL_HINT_TOUCH_MOUSE_EVENTS = 0). Default on, but OFF under Wine (the Deck: Proton turns
  touches into clicks; Steam Input has the trackpads) - txk_menu::MouseRate.
  Tests: --mouse=F:dx[:len], --mbutton=F:n[:len], TXK_MOUSELOG=1 (stderr "mouse:" lines, and why a move was dropped).
  Headless from logs\txv\ud (scratch runner: the PowerShell array form put the userdata path as the game - use a
  list in Python). Checked: 192 counts = 3 lanes (8 -> 5, 0.75 a frame), -640 = capped 3 lanes (8 -> 11), during
  pause "ticking 0" dropped, after a death state 6 dropped, window run the same, menu shot, smoke "txk title" pass.
  Not tried: open webs on the Vita, Unlocked on the Vita, a real mouse / spinner by hand, the Deck.
- DEFAULT TOP SPEED = UNLOCKED (owner, 2026-12-12: "default setting should be unlocked speed for the mouse
  control"): mouse_speed 0 in both TxKs, t4k_mouse_speed 0 in the launcher (label "Unlocked" there too) and the T4K
  helper's own default (no t4k_helper.txt). A choice already saved is kept. Checked: fresh Vita userdata, 640 counts
  = 10 lanes in one frame.


### TxK rings: what Tempest 4000 tells us (2026-12-07; owner: "is there anything we could learn from 4k to improve TxK")
- T4K (2018, flat screen) has the same two bonus rounds as the TxK PC beta, word for word ("FLY THROUGH THE RINGS",
  "FOLLOW THE GREEN PATH", "YOU MISSED A RING", ...). Its exe is plain x86 like the beta's: a second reference beside
  the Vita, easier to read. Scripts: scratchpad only (t4kfields / gencmp2 / spincmp, logs\txk_research\pe.py loads
  either exe).
- RINGS LAYOUT TABLE: T4K Win10 0x4b6578 (file 0xb4f78), 8 x 96 bytes = the beta's 0x50c590 value for value, except
  layout 0 field 18 (forward speed) 0.06 (beta 0.03). Read by the same code places, field for field.
- RING SHAPES: T4K's builder (0x40da10..) = the beta's (0x40cf00..): the same table reads (4, 5, 6, 11, 10, 13, 12,
  16 / 15 / 14, 16, then 7 six times) and the same constants (-pi/2, 0.15, 0.7, 0.3, 255, 6, ...; T4K adds a 1.0 and
  2 calls). Compilers differ (beta x87, T4K SSE), so instruction diffs are useless - compare field order + constants.
  So T4K's rings look like the beta's: it can NOT show the Vita's ring style (the Vita's builder is its own; needs a
  Vita picture / video or a Vita code dig).
- SPIN STEP: T4K keeps the beta's 0.0004 (two uses, as the beta's fadd / fsub at 0x4130bb / 0x4130cf: T4K 0x415587 /
  0x4155ab). So Llamasoft's 2018 PC release kept the beta's slow rings round (only layout 0 faster); the Vita's pace
  (forward 0.14, spin 0.002) is the Vita's own. Our default stays the Vita's (TxK = the Vita); "Original (VR demo)" is
  close to T4K's feel.

### T3K start-up failures name their step (2026-12-07; a player, Retroid Pocket Flip 2: ROCKNIX + FEX + GE-Proton
aarch64 + DXVK 2.7.1, v1.6.5)
- Report: t3k.exe exits with code 1 ~4 s in, window shown briefly or not at all; the last lines are "volume: ..." and
  "Native scene timing: ..." - no disc / drawing / audio message, so one of run()'s silent "return 1"s. Renderer
  choice (T3K_RENDERER), .mdf vs .nuz, --check, FEX x87 / TSO options: no change. Every other game works there.
- t3k_main.cpp StartupFailed(step, check, sdl): every start-up exit now prints "Tempest 3000 could not start: <step>"
  (program banks, stack address, initialize_driver_bss, prepare_boot_main, boot music, media frame / accept /
  delivery, window, renderer (+ SDL_GetError), begin_boot_worker, select_boot_controllers; the old disc / drawing /
  audio messages too) and, outside --check, shows it in a message box. The game loop's exits already printed
  ("Native flow stopped", "Live device error", "Native runtime: ..."). Checked: an empty .iso -> "reading the disc:
  NUON.RUN not found ..." exit 1; ctest 5/5, smoke t3k + menus pass.
- Waiting for the player's step. Their window appearing briefly suggests the renderer / boot worker / controllers.
- v1.7.2 reply: "begin_boot_worker" (also with T3K_RENDERER=software / opengl). FOUND: its last call start_worker ->
  NativeFrameRenderer::initialize -> t3knative::InitPipeline = the YCrCb GPU pipeline, which needs SDL's GPU renderer
  with DXIL shaders = Direct3D 12 (under Proton: vkd3d-proton; DXVK alone is D3D11). software / opengl can never pass
  it, and the RGB fallback is partial (planes, feedback throw) - so the GPU IS involved. Its reason was thrown away.
  Now (2026-12-07): begin_boot_worker(..., &why) names the sub-step (stack, writes, local_scratch, descriptor reads,
  load_worker data / code with destination / source / bytes, code hash, start_worker), the stack value, and the
  pipeline's reason: renderer in use, the "gpu" renderer's creation error (SDL_GetError), GPU driver, shader formats,
  first failing shader + SDL error; plus a line that T3K needs D3D12 / vkd3d-proton. Checked: T3K_RENDERER=software
  -> "renderer in use: software; it has no GPU device"; SDL_GPU_DRIVER=vulkan -> the gpu renderer's creation error
  then direct3d11; normal --check run + ctest 5/5 fine. Owner then chose Vulkan shaders: see "Vulkan (SPIR-V) shaders".

### Vulkan (SPIR-V) shaders (2026-12-07; owner: "if we need vulkan shaders to support more people, just do that now")
- Why: T3K needs SDL's GPU renderer; with DXIL only that is Direct3D 12 = vkd3d-proton under Wine / Proton, which
  ARM handhelds (FEX + Turnip; the Flip 2 player), older Linux GPUs or setups without D3D12 may lack. Vulkan
  shaders let SDL GPU use Vulkan directly (winevulkan). T2K / T81 also get their CRT looks there.
- Frogacuda's Android T3K (github.com/Frogacuda/Tempest-3000-Android-Native, MIT; built from our T3K, app id
  org.tempestcollection.t3k) already runs SDL GPU on Vulkan with SPIR-V of the 11 T3K shaders. His HLSL = ours
  except ycc_temporal (his newer "Preview 11" variant, other cbuffer). His binaries are not byte-reproducible
  (stripped, another optimiser) - we compile our own; the binding layout is the same (checked by parsing both).
- tools/build_shaders.py: DXIL with the Windows SDK's dxc (as before), SPIR-V with the official DXC release
  unpacked to third_party/dxc (gitignored, build tool only; v1.10.2611). The SDK's dxc made T2K's 6 DXIL with
  other bytes than the committed ones (older SDK then): `--spirv-only` keeps the committed DXIL; the 11 T3K DXIL
  came out identical. SDL GPU Vulkan layout: fragment textures = combined image samplers in set 2 (binding = slot),
  uniforms set 3; every tN has its sN, so the script adds [[vk::combinedImageSampler]][[vk::binding(N,2)]] to a
  temp copy. Flags -O3 -fvk-use-dx-layout -fspv-target-env=vulkan1.0. Output src/shaders/*.spirv.h (committed).
- src/gpu_shaders.h: GPU_SHADER(name) = both forms; Fill() picks DXIL, else SPIR-V (Frogacuda's order);
  CreateRenderer(): "gpu" with DXIL (Direct3D 12) -> "gpu" with SPIR-V (Vulkan) -> SDL's default; failures text.
  Used by crt.cpp (T2K / T81) and t3k_native.cpp. TEMPEST_GPU=vulkan tries Vulkan first (tests; the Deck
  comparison; a player whose Direct3D 12 starts but misbehaves). Logs say "GPU driver direct3d12 / vulkan".
- Checked (Windows, RTX): T3K --check on D3D12, TEMPEST_GPU=vulkan and SDL_GPU_DRIVER=vulkan (the D3D12 attempt
  fails -> Vulkan): same final memory D21D6087B9304FE1 / 3558 pictures; window pictures at 400 / 1500 differ at
  most 1/255 on 0.01-0.03% of pixels. Hidden --check windows don't wait for Vulkan presents (3 s vs 31 s); visible
  (new test switch T3K_CHECK_VISIBLE=1) both 31 s. T2K windowed CRT++ (crt=2): Vulkan vs D3D12 3.5% pixels
  differ, max 83 - two D3D12 runs differ as much (2.8%, max 87; trails follow real time); picture looks right.
  ctest 5/5, smoke 10/10. NOT checked: T2K bonus round (m7) / scar transition on Vulkan by eye, any real Linux /
  ARM device, Deck performance with TEMPEST_GPU=vulkan.
- Open: if Direct3D 12 starts on a device but T3K's shaders fail there, there is no automatic retry (the renderer
  is made before the pipeline) - TEMPEST_GPU=vulkan in the launch options is the way round.

### T4K 16:9 width on narrower screens (2026-12-07; a player: the 4th warp gem cut off on the Deck's 16:10)
- Owner: "keeping the width in tempest is key, and adding height is more helpful" - no setting (T4K_VERT_PLUS=0 in the
  environment turns it off, for tests).
- FOUND: every 3D view takes tan(pi/8) (45 degrees vertical; one view tan(x * pi/4)) and divides the width by the
  render aspect (w / h from [object + 0x2b2c] / [+ 0x2b30]): fixed vertical view = Hor-, a 16:10 screen loses ~10% of
  the width. The CRT tan (Win10 0x4acb00, Win7-8 0x4acb90) takes and returns xmm0. At start-up the game also stores
  (w/h)/(16/9) in two globals (0.9 at 16:10; Win10 0x4ddfb4 / 0x4de414) used by 2D HUD layout code (0x4086e0 ...).
- FIX (src/t4k/xinput_proxy.cpp PatchWideViews / WideTan): the helper finds the view setups by pattern - movsd / mulsd
  xmm0,[angle = pi/8 or pi/4, float precision!] + call within 16 bytes, and a "2C 2B 00 00" (the width read) within
  0x80 bytes - 6 views in each exe (Win10 and Win7-8 are different builds: same 6, other addresses). A square view
  (into a texture, no width read) and an unrelated pi/4 are left alone. The calls go to WideTan: tan x max(1,
  (16/9) / aspect), the aspect from the game's own object (the global loaded near the width reads, size checked).
  Log: t4k_autostart.log ("16:9 width: 6 views", "screen W x H ... view height x K").
- TESTED (a copy of Win10 in logs\t4k_test, saves in Documents\Tempest4000_Savedata backed up to
  logs\t4k_savebackup and restored - the game always writes there; test runs change UserPrefs): starts clean, title
  at 1280x800 shows the 16:9 width (smaller, more room above / below; logs\t4k_shots\cmp30.png off vs on), 1280x720
  unchanged (x 1.0). Test switch T4K_TEST_MODE=1280x800 (the mode instead of the desktop's; with display scaling the
  game then draws in the window's top-left quarter - test only).
- NOT TESTED: play (the game ignored injected XInput presses - probably detects pads another way; no attract demo),
  so the warp gems, the 2D HUD (score / lives use the 0.9 globals) and the Win7-8 build (the Deck's) in play are for
  the owner by hand.
- OWNER ON THE DECK (same day): the 16:9 width on every view looked "quite zoomed out ... the HUD should be our key".
  Geometry check (the player's pre-fix shot): the gem row ends 675 px right of centre at 800 high, so even on a real
  16:9 screen it is only ~2.5% of the width from the edge - one zoom for everything can't make the play area bigger
  without cutting the gems again. So SPLIT BY VIEW: per-view stubs (WideTan0..7, the order found, the same 6 in both
  builds) + test switches T4K_VIEW_K=k0,k1,... ("-" = normal) and a view-use count in the log (first 3 minutes of
  every run; T4K_VIEW_LOG=1 all the time). On the title, each view put back to original in turn
  (logs\t4k_shots\vk_sheet.png): view 0 = the tunnel behind, view 5 = logo + all text, view 4 no visible change
  (same routine family as the UI: 0x48ada0, called by the width / 1920 UI function 0x48fc9b). Title uses views 0, 4, 5;
  1 - 3 only elsewhere (play, we expect).
- NOW: views 4 + 5 (the overlay) keep the 16:9 width; views 0 - 3 (play area) the game's own framing. Title at 16:10:
  logo / text margins as at 16:9, tunnel full size (logs\t4k_shots\fin_sheet.png). Still unseen: play - whether the
  HUD + gems are drawn by view 4 / 5 (if a gem is cut again, they are in a play-area view: the log's view counts in
  play tell which).
- Keyboard: the readme says Enter = A, but keys sent from a script (focused window, Alt trick) were ignored too.

### T4K spinner / mouse (2026-12-09; owner: "add mouse/spinner to T4k's helper")
- The game has no mouse (pad via XInput ordinal 2, keyboard via window messages). Helper src/t4k/xinput_proxy.cpp
  PatchClawStep / ClawStub / ClawMouseC. Same in both builds (field offsets equal; only data addresses differ).
- FOUND (Win10 addresses): pad reader 0x48d8c0 -> state block [0x543f7c] (+0 buttons, +4 LX ... floats, dead zone
  9000); it TAKES A NEW STATE ONLY WHEN dwPacketNumber CHANGES (why injected presses were "ignored" on 2026-12-07).
  Input merge 0x406510 -> game ([0x543ec0]) + 0x21c8, stick X = [game + 0x21d0]. Claw update 0x41d8b0 (esi = claw,
  [claw + 0x20] = game): position in lanes = double [claw + 0x28], velocity [claw + 0x40] from stick X x
  [game + 0x7388] (-1: stick right lowers the position) or the stick's Y along the claw's angle; step = velocity x
  [game + 0x24] (frame step in 60ths: 0.5 at 120 Hz) x ...; then wrap (closed web: [game+0x735b] & [[game+0x6474]
  + 0xc0]) or stop at 0 / [game + 0x7384] - 1. Lane shown = int(pos + 0.5) mod count ([game + 0x10964]).
- HOOK: the step's "cvtps2pd xmm1,xmm0 / addsd xmm1,[esi+0x28] / movsd [esi+0x28],xmm1" (unique pattern) -> ClawStub
  adds ClawMouseC's lanes (all registers kept). 64 counts a lane x setting, travel capped at 3 lanes, spent at <= 0.75
  lanes a 60 Hz frame, stopped at open-web ends (rest dropped), counts dropped when no claw update for 0.15 s.
  Mouse: raw input on the game window (CreateWindowExA import hooked, window subclassed). Buttons into XInput: left
  A (fire), middle B (Superzapper), right RT (jump), on the first connected pad; no pad: after a mouse button press a
  pad of just those buttons stands in on user 0 (so a mouse-only player gets through the menus). Own packet numbers.
- Settings: launcher menu TEMPEST 4000 "Spinner / mouse (0 = off)" t4k_mouse (default 1), "Spinner direction"
  t4k_mouse_reverse -> PrepareT4K writes t4k_helper.txt (mouse = / mouse_reverse =) beside each program. No file
  (started from Steam directly) = on, 1x.
- Test switches: T4K_TEST_PAD=T:what[:len],... (a b x y lb rb start back up down left right, lx= / ly=, mdx=N one-shot
  mouse counts, mleft / mright / mmid; only mouse steps = no pad) + claw position log; T4K_TEST_DUMP=T,... (game
  object dumps). Runs with the test copy logs\t4k_test write the owner's Documents\Tempest4000_Savedata: back it up
  (logs\t4k_savebackup2) and restore. Title ~10 s, A at 11 / 14 / 17 -> play ~19 s (level 1, 24 lanes, closed).
- CHECKED: 64 = 1.000 lane, same way as stick right; -128 = 2 back; 640 = 3 (cap); 32 = half (stays); level 3
  (open): stops at 13.99 (the game's own end), leftover dropped, 64 back answers at once; mouse-only: menus by left
  button, fire, Superzapper (logs\t4k_shots\s2_sheet.png); settings file 0.5x reversed / off read.
- OWNER'S FIRST TRY (same evening, wireless keyboard / trackpad): nothing. The log had no "first mouse input": the
  game DESTROYS ITS FIRST WINDOW and makes another (same class OVRAppWindow; CreateWindowExA at 0x4907f2 / 0x490a71),
  and only the first had been subclassed / registered. Now every top-level window is (original procedure kept in a
  window property). One-time "diag:" log line at 13 s (procedure ours, messages, raw events, registration, focus).
- OWNER 2026-12-12 (Steam Controller, trackpad = mouse, T4K started by the launcher through Steam): the claw turned,
  mouse 1 / 2 did nothing. Steam's overlay (Steam Input) diverts XInputGetState in every XInput DLL of the game - our
  export too - so AddMouseButtons never ran (his log: no 13 s "diag:" line, which only that function writes). Same as
  the TxK PC beta 2026-12-04. FIX: HookImport points the game's XINPUT1_x #2 import at GameGetState (internal);
  KeepImport (window procedure + claw update) puts it back if rewritten. Test: T4K_TEST_STEAM_DETOUR=1 diverts our
  export to the pad without mouse buttons (as Steam); + T4K_TEST_OLD_IMPORT=1 = the bug. Test copy of Win7-8 in
  logs\t4k_test (saves backed up to logs\t4k_savebackup3 and restored), T4K_TEST_PAD=11:mleft:0.3,14:mleft:0.3,
  17:mleft:0.3,24:mdx=64,27:mdx=64: fixed = in play from 14 s, claw 8 -> 7 -> 6; bug = stuck at the title, no "diag:".
- Same day, the LAUNCHER after T4K took only the keyboard: Steam's virtual XInput pad is taken away while the Steam
  game runs and handed back with no WM_DEVICECHANGE; SDL 3.4 re-scans only on those (SDL_windowsjoystick.c: its XInput
  slot poll runs only when the notification window fails). FIX: launcher RedetectReturnedPads - XInputGetCapabilities
  on slots 0-3 once a second; a slot that comes back -> SDL gamepad subsystem quit + init, every pad opened again
  (stderr "launcher: XInput pad back"). OWNER-VERIFIED 2026-12-12 (Steam Controller): mouse buttons in T4K and the
  launcher's pad after quitting both work.
  The scripted mdx= steps skip the window path - test real input with SendInput (scratchpad mousemove.ps1; the
  INPUT struct is 40 bytes on x64) or by hand. Owner then swiped during a test run: claw moved (fixed).
- TOP SPEED SETTING (owner, same evening): launcher "  Top speed" t4k_mouse_speed 15 / 30 / 45 (default) / 60 / 90
  lanes a second or Uncapped (0) -> mouse_top_speed in t4k_helper.txt; uncapped = all counts at once, no 3-lane cap.
  BUG FOUND with it (also in the first build): the game wraps a closed web only while ITS OWN velocity points that
  way ([claw + 0x40]), so with the mouse alone the position went below 0 (-1.6 logged: a negative lane). The helper
  now wraps closed webs itself by the game's lap ([game + 0x7384] + 1 = 23.99 on level 1). Checked: uncapped 8 - 10 ->
  21.99, + 20 -> 18.00; 15 lanes/s = 0.125 an update at 120 Hz; 45 as before.
- MOUSE BUTTONS + ATARI VIDEO (owner, same evening): launcher "  Mouse 1 (left)" .. "  Mouse 5 (side, forward)"
  (t4k_mouse_left / right / middle / x1 / x2 = fire / jump / zap / pause / menu / none; defaults fire, jump, zap,
  none, none) -> mouse_left = ... in t4k_helper.txt; the helper presses A / RT / B / LB / X. "Skip the Atari video"
  t4k_skip_intro -> skip_intro: the game plays Assets\Atari.mp4 with MFPCreateMediaPlayer (0x490872) in its FIRST
  window (that is why it makes two); on failure (js 0x4909c8) it destroys it and makes the game window, as after the
  video - the helper fails it on purpose. Title at ~6 s instead of ~10. Checked: video gone (white video frames at
  2 / 4 s without the setting), left = zap / right = fire in play (logs\t4k_shots\rm_sheet.png).
- NOT TESTED: a real mouse / spinner by hand, a real pad + mouse buttons together, jump (needs the power-up), the
  Win7-8 build and Proton / the Deck (raw input there), bonus rounds / warp (the claw update's other states skip us).

### T81 spinner / mouse (2026-12-07; owner: "mouse / spinner controls for Tempest and Tubes")
- Tubes is a version of t81.exe, so one change covers both. As T2K's: relative mouse X (USB spinners are mice), SDL
  relative mode while on and the menu is closed, counts gathered across presents and handed to the first emulated frame;
  mouse left = fire, right = Superzapper. Menu CONTROLS "Spinner / mouse (0 = off)" t81_mouse (default 1), "Spinner
  direction" t81_mouse_reverse. t81_main.cpp MouseSpin / SpinFrame; PlayFlip = the old play / choosing-screen sign.
- MEASURED (T81_RAMDUMP + new T81_RAMFULL=1, RAM 0x200 = the claw's lane 0-15, CURSL1): 16 spinner units = 1 lane
  exactly (stick: 4.8 units a frame at full push). So 0.25 unit a count = 64 counts a lane, T2K's rate.
- PITFALL: the game reads a 4-BIT spinner counter (the difference mod 16 a frame): 16 units in one frame moved nothing,
  160 moved one lane. So mouse counts go into travel still to do (capped at 3 lanes, 48 units) spent at most 7 units a
  frame, shared with the stick (stick + mouse <= 7). The stick alone is now clamped at 7 too: Spinner speed past ~1.45
  would have wrapped (full push at 3.0 = 14 units, read as -2) - a latent bug, never reported.
- Test: --mouse=F:dx[:len] (counts a frame; headless or window). Checked headless in play: -640 = 3 lanes (cap),
  32 + 32 = 1 lane, 5 x 16 = 1.25 lanes; right = the same way as stick right. Smoke t81 (both versions) + menus pass.
- Not tested: a real mouse / spinner by hand, the choosing screens (RATE YOURSELF) with the mouse (PlayFlip as the
  stick, so they should go the right way).

### T2K spinner / mouse (2026-12-06; a player asked about spinner controls)
- USB spinners show up as mice; t2k.exe used no mouse at all. Chosen (owner): the T3K "mouse with the pad" way, not
  the game's own rotary mode (hidden Controller Type unlock, and the rotary replaces the pad's directions).
- t2k.cpp g_mouse: relative mouse X counts x 1/64 lane (T3K's rate) x setting t2k_mouse (default 1, 0 = off; menu
  CONTROLS "Spinner / mouse", "Spinner direction" = t2k_mouse_reverse) -> lanes still to travel, capped at 3, spent
  at up to 0.75 lanes a tick through the claw hook's velocity; overrides the stick while travel is left (also with
  the d-pad held). AfterFrame takes off velocity x ticks, and drops the rest when the claw moved less than half of
  it (the end of an open web) so turning back answers at once. Kept in Mark / Rewind (run-ahead frames get no new
  counts). main.cpp: SDL relative mouse mode while on and our menu is closed; counts gathered across presents, given
  to the first emulated frame; mouse buttons left = fire (B), right = jump (A), middle = Superzapper (Y).
- Test: --mouse=F:dx[:len] (headless or window) + --trace. Smoke script to play (presses 400..1500 b): 64 counts =
  1.000 lane exactly; -640 = 3 lanes (cap) in 4 ticks; across lane 0 <-> 15 both ways right; level 8 (open web, 11
  lanes, cheat_levels=1 + 7 x right in level select): stops at 10.25, leftover dropped, -64 moves back at once.
- Not tested: a real spinner (counts per turn vary by make; Sensitivity covers it), the Deck trackpad, mouse buttons.

### T2K HUD corners: many lives pulled the warp pyramids left (2026-12-06; a player's report + screenshot) - FIXED
- The wide-window HUD split (main.cpp, hud_corners) groups screen3's lit columns (gaps of 16+) and sends each group
  to the nearer top corner. 7-8 lives (setlives: x 48 + 32 per life, max 8, rows 30-46) reach x ~298, under the
  pyramids (showscore: centres x 256 / 288 / 320, rows ~8-29): one group, centre < 192 -> everything went left and
  the pyramids sat mid-screen. Fix: the rows 0-29 (score, pyramids) and 30+ (lives) are grouped apart.
- Repro (window run; --poke now works there too): starting lives 8 = --poke=1:802428:0008 --poke=1:802B76:0008
  --poke=1:802BD4:0008 (the three `move #3,lives` immediates, text base $802000); pyramids = warpy $E8C4 1 / 0 /
  FFFF each with show_warpy $E9CE = 1 (frames 1700 / 1720 / 1740); smoke-test presses, --winsize=1280x720
  --winshot=1900. lives = $7D3C (data base: listing + $4000). logs/livesbug/fixed.png (3 and 8 lives after).
- Not tested: head-to-head (its HUD is split the same way per band).

### T2K bonus round height: original by default, "Full range" setting (2026-12-06; a player: "up/down inputs randomly lock up")
- Owner also saw rings too high / low to reach. Source read (yak.s m7run ~4808, inertcon ~18417, run_gate ~4944,
  courses ~22996); the round is the original 68K code (nothing of ours touches it; input path fine: stick + d-pad
  feed pad_now U/D). Not run in the emulator - source reading only.
- Rings are NOT random: 8 fixed course tables (bonus N uses course (N-1)&7 via bolev1). Record = time, x, y, type
  (1 = zup, 2 = zdn: the arrows, set iycon velocity -/+$80000; 3 = speed up; 4 = end). Hit = |vp - ring| < 8.
- Height: iycon limits +-$1400000, vp_y = v >> 3 -> pushing reaches +-40 only (rings up to +-47). Beyond that only by
  an arrow's push or coasting (friction $2000/frame; an arrow coasts ~31 units). TRAP: inertcon stops the velocity
  dead (instop) when you push toward a limit you are past - holding the arrow's direction kills its push (= "can't
  go high enough"), and past the limit that direction does nothing (= "inputs lock up"); the other way works.
- Rings beyond +-47 per bonus 1-8: 10, 0, 17, 17, 10, 33, 33, 0 (bonus 6 / 7 reach +-112). Repro: menu cheat "Warp
  to a bonus round after this level". Heights: python -I tools/t2k_courses.py reference/tempest2k/src/yak.s.
- OWNER'S DECISION (first): keep the game as is; asked the player.
- ADDED 2026-12-06 (owner + player chose it): GAME > "Bonus round height" (t2k_bonus_height): Original (default) /
  Full range. t2k::BeforeFrame writes iycon maxv / minv ($7D0C / $7D10; iycon = $7CFC, data = listing + $4000) every
  frame: +-$1400000 or +-$3C00000 (= +-120 > the highest ring 112). Only the bonus round uses iycon; static data, so
  Original puts the game's own values back at once. Measured (headless, held 320 frames): Original +-40.5 / -40.7,
  Full range +120.1 / -120.9; the picture at +-120 fine (emulated and remaster window; logs/bonush/heights.png,
  win_up.png). Repro of a fresh bonus round (~540 frames, 2361-2899): smoke-test presses + --set=cheat_keys=1
  --poke=1950:E8C4:FFFF --press=2000:start (Option skips level 1 with warpy -1), hold --press=2370:up:320, --peek
  =2361:2699:7CFC (v; height = v / $80000). logs/m7bug/slot1.state ends after 122 frames: too short for this.
  Not hand-played: whether every course is comfortable at full range (owner / player to judge).

### T2K sound underruns (2026-12-06; owner: "a little clippy, effects cut each other off"; a Mac player via CrossOver: glitchy)
- THE CORE'S SOUND IS CLEAN: tools/wav_glitches.py on 92 s of headless level-1 play (--wav, logs/snd/play.wav): peak
  -8.5 dBFS, nothing near full scale, no flat tops, no isolated jumps (steps >= 4000: none). The volume gain (T2K x2.28)
  meets the soft limiter (-3 dBFS) only at master 1.0 and only on the loudest peaks (owner's master 0.6: never).
- THE REAL-TIME PATH RAN DRY: frames are paced by the wall clock; the queue was never managed (no cushion, a whole
  frame dropped past 100 ms). Measured with SDL's get callback (the device asking for more than is queued = a gap):
  the queue was a sawtooth (drains ~2 ms a second, then a catch-up frame) with its low point at 0-2 ms, and the device
  ran dry every few seconds even on the owner's PC (WASAPI, 10 ms periods); random 30 ms stalls (SOUND_TEST_STALL=30,
  a jittery machine): underruns in most seconds.
- FIX: src/audio_pace.cpp (shared; t2k + t3k - t81 / txk still queue the old way): a cushion (30 ms, at
  least 1.5 device periods) held by nudging the playback speed at most 0.5% (SDL_SetAudioStreamFrequencyRatio; in
  practice +-0.1%), the device primed (paused until the cushion is there) at start and after sound stopped (menu,
  pause: no sound for 150 ms), an underrun during play raises the cushion 10 ms (to 120 ms) and primes again.
  Measured: normal 29 s, no underruns; 30 ms stalls 23 s, none (was most seconds); 50 ms stalls: two in the first
  2 s, cushion 50 ms, then none. Cost: ~25 ms more sound latency.
- Test switches: SOUND_LOG=1 (per second: underruns, queue range, cushion, speed), SOUND_TARGET_MS=n, SOUND_PACE=0
  (the old way), SOUND_TEST_STALL=ms (t2k main loop). SDL_AUDIO_DEVICE_SAMPLE_FRAMES had no effect on WASAPI.
- The first launch of a freshly built exe sits ~25 s before its first frame (scanner?) - not a bug of ours.
- "Effects cut each other off": not settled - the Imagitec synth's voice priorities (sfx_pri, fox / PLAYFX2) are the
  original game's; compare with a BigPEmu recording of the same moment before blaming the emulation.
- Sample table for later native sound: mwenge's book "Tempest vs Tempest" pp. 302-305 (samtab $9AC800: 40-byte
  entries, name / priority / period / start / length / loop).

### Buttons, menu, camera (2026-11-08)
- Game's own button meaning (fire_1/2/3 at yak.s ~23980, changeable in its options): Jag B = fire, A = jump,
  C = Superzapper. pad_now: bit 29 A, 28 Pause, 25 B, 13 C, 9 Option; keypad: 1/4/7 = view 0, 2/5/8 = view 1,
  3/6/9 = view 2 (donkeys, yak.s ~13814), 0 = music on/off, 6 = warp and Option = skip level (cheat mode
  only), * + # = reset, * + # + Option = clear EEPROM.
- Owner's layout (main.cpp ReadPad): A fire, X / RT jump, B / RB Superzapper, Y Option, Start Pause, Back = our
  settings menu (pauses emulation), LB = camera view cycle, LT free.
- Camera: `view` $E350 (0 standard follow, 1 whole web fixed, 2 close-up); the game resets it to 0 on game
  select. Setting camera_view is written every in-play frame, so the choice persists.
- Menu: src/menu.cpp, SHARED by every game program: a game registers its page with menu::SetPage
  (src/<game>_menu.cpp; items show via `when` lambdas, game actions numbered from menu::kGameAction; menu::SetAccent =
  its launcher colour) and its controls functions with controls::Setup. Look (2026-11-17): the launcher's (pixfont).
  One layout in every game: Resume / GAME / CONTROLS / PICTURE / CRT / CHEATS / Return to launcher; folds inside a
  section = Page::Sub ("Fine-tune stick", "Fine-tune look", "Fine-tune CRT", "Buttons" = Page::Binds); a label's
  leading spaces indent it under the item above; Fullscreen shows On / Off. The launcher passes --from-launcher (last
  item "Return to launcher"). t3k.exe: the emulation thread parks (emu_pause / emu_parked) before the menu may change
  settings. Changes save at once via settings::Save (keeps the file's comments). Esc opens it on the keyboard.
  Tests: --menu / --menu=all (sections open), MENU_ALL_SUBS=1 (folds too), MENU_SELECT=N (selection N rows down).
  Owner's T2K top speed choice: lr_max_speed 0.41.

### Pause line, quit to title, remapping, save states, EEPROM (2026-11-08)
- Pause screen hook: paustuff's npspri $80DE3C "tst vadj" ($E9F8) -> jsr $DFFD80: if port $DFFE20 != 0 it prints
  the 0-terminated string at $DFFC00 with the game's centext ($80408A) + cfont ($7B58) at y 200. Lower-case
  text = the font's small caps. Main shows "press <first Option button> to quit to title" while pawsed ($E854).
- Quit to title: write z ($E9B0) = 1 and auto ($E9B6) = 0, as checkpause ($80DD48) does for keypad * + #.
  Works from the pause screen (melt transition to the title). Also in the Back menu.
- Remapping: src/controls.cpp, settings bind_<a|b|x|y|lb|rb|lt|rt|start|ls|rs> = fire|jump|zap|option|pause|
  camera|none. Menu: A on a function, then the button (pressing a bound one again unbinds it); Back cancels.
  Back, d-pad and left stick are fixed. Defaults: A fire, X/LT/RT jump, B/RB zap, Y option, Start pause, LB cam.
- Save states: menu slot 1-5, userdata\states\slotN.state (~2.6 MB, core format v17). Headless
  --savestate=F:file / --loadstate=F:file: restored run is pixel-identical to the original 149 frames on.
- EEPROM: the frontend's job in libretro (the core packs eeprom_ram into its SAVE_RAM buffer on every write and
  unpacks the buffer on the first retro_run). userdata\tempest2000.eeprom, loaded before the first frame,
  written when changed (checked every 60 frames) and at exit, old copy -> .bak. Keep a missing file as the
  core's all-zero buffer, NOT 0xFF: eepromload rejects the chip unless word 63 = $6510, and eepromsave only
  writes words that differ from epromcopy, so an all-ones start leaves stale words -> checksum fail -> reset.
  The game saves on unpause (yak.s ~14325), option changes, high scores, clearee.

### Remaster renderer
Survey + design: REMASTER.md (frame structure, GPU modules, call sites, capture / compose / interpolate plan).
Tools: core line-A host traps (src/traps.cpp), `--gpulog=F0:F1:file` (src/gpulog.cpp).
reference/tools/rmac is a clone of the assembler; building / running it was refused by the permission
classifier (downloaded code) - ask the owner before trying again.

### T2K leftovers (from the 2026-11-09 list; the rest is done - REMASTER.md steps 7-15)
4. Unseen in tests: "Excellent" / one-up graphics, the AI droid's zap, Beastly mode (cheat_beastly unlocks it now).
5. QoL: remember the window size / position; menu items for run_ahead (0-4) and hud_corners.
6. Performance: 4K with CRT++; a low-end GPU (Steam Deck class) if that's a target.
7. Open questions: the psycho bonus sphere invisible on the original (left to the GPU); the owner's "offset ghost
   image of the UI" (not reproduced; ceiling bonus mfudj merge 8 lines low is a candidate).
- FIXED 2026-11-29: bonus round end (win or fail) left the mode7 ceiling / ground on screen over the failfade melt
  (and a stale copy past 4:3 in the warp flash). The scar / ripple takeovers cleared the old capture lists but not
  g_m7s / g_voos / g_segs / g_spheres; now one ClearDraws(scr) in remaster.cpp for clearscreen, scar and ripple.
  Repro: owner's state logs/m7bug/slot1.state (inside the m7scr bonus). Completing it headless: NOP run_gate's two
  `bpl mist` (--poke=1:805BCA:4E71 805BCC 805BE4 805BE6: every gate counts) -> the end at ~8750; logs/m7bug/
  pre_end.state (frame 8400; the ROM poke isn't in the state, so in the window it fails - same melt).
  Forced win: --poke=10: routine $E326 = viccount $806016, demo_routine $E400 = failfade $806086, pongx $E3C8 = 150
  (logs/m7bug/win12.state).
- FIXED 2026-12-01: the bonus round's end "Excellent / 20,000 Bonus" (vicbon -> bobo -> yh, camel rex, caller $807152,
  yh's only caller) was left to the GPU, drawing into a buffer whose background is our scar feedback (versiondraw), so
  the window never showed it. Now a captured rex (RexCaller) while remaster_feedback is on (off: the GPU's, as before),
  its dots NOT grown by remaster_particle_size: the spread dot matrix through the feedback IS the "particle words"
  look (grown dots made solid letters). Repro: headless from logs/m7bug/pre_end.state with the 4 run_gate pokes,
  --savestate=500 -> logs/vic/vic500.state (in vicbon), then window --winshot 30 / 150 / 250 vs --set=native=1;
  compare with --set=crt=0 (CRT++, the T2K default, adds a blue glow / bleed that looked like a difference).
  The gate-pass bonus words in the round (xbon -> draw_mpixex, already ours) were checked too: present
  (logs/vic/round125.state, +8..+32).
- AUDIT 2026-12-01 (before a release; owner: "we've picked up a few by luck"). Tool: RM_AUDIT=<file> (remaster.cpp)
  logs every distinct gpurun (caller, module, mode, target buffer, OURS / GPU, HIDDEN = a play buffer the window
  doesn't show because our feedback replaced it - FeedbackLately) and every 68K blit into a play buffer (caller = the
  return address: the PC is in WaitBlit). Runs: tools/t2k_audit_states.ps1 (every T2K state 3000 frames, boot attract
  40000, both m7 wins via the run_gate pokes), tools/t2k_audit_routes.ps1 (from logs/modesel.state: Traditional, Plus +
  AI droid, Duel, all firing; play.state + pause), then tools/t2k_audit_report.py and t2k_audit_sites.py (every
  `jsr gpurun` in the source: reached or NEVER). Routes: menus ignore input until ~frame 200; confirm = b.
  RESULT - nothing else invisible: HIDDEN + GPU is only the psycho bonus sphere (wwear $806276, deliberate, see above),
  llama mode 0 clears and the 68K's clrscreen blits (nrstlvl, h2hover). Left to the GPU but visible (original
  resolution, in the emulated picture), all Duel: the shots (draw_h2hshot -> cringbull / gringbull, camel mode 3
  crex $807994, ~7000 calls in 8000 frames), the claws' rez-in rings (draw_h2hclaw rezza, horse mode 1 pring2 $80FB10)
  and death sphere (horse mode 2 psphere $80FABC), the H2H power-up explosion (pprexloop, horse mode 1 $8077E4); plus
  text into screen3 (the overlay, by design). Live but never reached: glocube (Beastly congratulations: antelope scar,
  generic takeover), draw_adroid / nohorra (ox fline, generic), nomo (ox starseg, generic), clearfeed (scar), ringbull
  (an enemy-bullet variant: camel mode 4 rex NOT in RexCaller -> GPU), paustuff (stoat, generic text). The rest of the
  NEVER sites are marked unused in the source (polydemo*, rxdemo, sthiing, stunl, text_o_draw / todr1, pyrfb, feedback,
  sner, scapa).
- Owner's test states: logs/owner_star.state (warp starfield between levels), logs/play.state (in play, level 1),
  logs/demo6400.state (attract demo, pixel explosion at +104..+170).

### Native T2K: Frogacuda's reconstruction (received 2026-12-08)
- WHAT: Frogacuda sent his native Tempest 2000 (zip in Downloads; no public repo yet - credit him by name only):
  ~16,700 lines of C++, function by function from mwenge's source, checked against BigPEmu (his docs: src/t2k_runtime/
  docs, NATIVE-COVERAGE.md). Owner played his build: "very good". It sits ALONGSIDE our emulated t2k.exe for now
  (owner): t2k_native.exe, launcher UP / DOWN on Tempest 2000 = JAGUAR / NATIVE (launcher setting t2k_version).
  Supersedes our own native T2K study above (his object motion is sampled per displayed picture = smooth at any
  refresh: the 120 Hz goal).
- LAYOUT: src/t2k_runtime/game = his src/ (all of it, t2kn_game library, cmake/Tempest2kNative.cmake); app = his
  front end (app/collection main.cpp, collection_window.h = host: clock, input, presentation; collection_menu.cpp =
  its page; collection_input.h = stick modes / spinner); docs = his write-ups. NOT taken: his tests/ tools/ (BigPEmu
  captures) and docs JSON inventories. His shared/ UI files were identical to ours (only pads::Other added to ours +
  his settings defaults: direct_deadzone / curve, t2k_enhanced, t2k_frame_cap, t2k_spatial_audio, t2k_two_effects).
  It shares userdata\settings.txt with t2k.exe (same keys for bindings / stick / camera); its own
  tempest2000-native.eeprom; log userdata\logs\t2k_native.log. Finds the cartridge by CONTENT (FNV hash of the 2 MiB
  1994 image) in game\ then beside the exe.
- HOW IT RUNS: game data at the Jaguar addresses in GameMemory (2 MiB RAM + DSP / GPU RAM); the foreground is a scene
  state machine (CartridgeSession) advanced by CartridgeRuntime::step_foreground (about 30 returns a game second);
  device time = the Jaguar master clock (26,590,906 Hz NTSC). Every GPU draw goes through submit_gpu_draw
  (gpu_storage.cpp), in_buf / mode $F03FFC / screen $F03FF8 at the original addresses (where our remaster capture
  can attach: next step). Enhanced graphics: after each game update the runtime copies memory (scene_) and REDRAWS
  the world for every displayed picture from the copy, motion sampled at the picture's time (service_presentation);
  native buffers = hi-res framebuffer pages (Direct3D 11 triangles, CPU fallback). Original: the cartridge picture.
- SAVE STATES (2026-12-08): menu GAME > Save slot / Save state / Load state (BOTH close the menu: the menu opens
  inside a foreground step, the save / load runs right after that step returns). Files userdata\states\
  t2kn_slotN.state (~2.1 MB; t2k.exe's are slotN.state). game/state_archive.h: StateWriter / StateReader + a
  state(archive) member per class (GameMemory, CartridgeDevices + JaguarClocks + HostAudioMixer, ElapsedMotion,
  CartridgeRuntime: session, player, ~25 timing fields), the field list written once for both directions; header
  checks (magic, version, region, timing mode); a refused load restores the game from a backup taken first.
  Not in a state: the EEPROM (scores / options stay the file's), settings, graphics caches (reset_graphics rebuilds
  the native buffers; before saving, Enhanced pages are made readable in RAM). Host after a load
  (Collection::loaded_state): clock start rebased to the loaded game time, queued sound and stick motion dropped.
  No mutable statics in his code (checked).
- TEST: ctest t2kn_state (tests/t2kn_state.cpp; ~9 s): scripted pad play, save at points, play on recording RAM +
  scene + time per step, load into the same runtime and a fresh one, both must repeat step for step; a cut state is
  refused and changes nothing. Sweep run: points every 10 s to 300 s (play, menus, web choice, Game Over), 60 / 60
  identical in Original AND with T2KN_STATE_ENHANCED=2 (CPU native buffers). Lesson: hash structs FIELD BY FIELD -
  padding bytes differ between runtimes (3 false failures in menu scenes until fixed). Not covered by the script:
  bonus rounds, two players / Duel. Real exe: T2KN_STATE_TEST=5:load,12:save,20:load,30:load + --quit-after=36
  (game seconds) -> messages in the log / stderr; 62 s of game time played in 62.6 s wall (pacing right after loads).

### Native T2K: our remaster renderer (Graphics: Remaster, 2026-12-08)
- Setting t2k_enhanced: 1 Enhanced (his), 0 Original, 2 Remaster (ours). Remaster = his ORIGINAL pipeline (one
  picture per vertical blank) + our capture + the emulated t2k.exe's window (our layer, picture over it with black
  see-through, HUD strip at the top corners on non-4:3 windows, scar feedback / melts, CRT). Remaster options +
  CRT section in his menu (as t2k.exe's; xBR not ported: Sharp / Soft only).
- RENDERER chosen at start: Remaster -> crt::CreateRenderer (SDL GPU: D3D12 / Vulkan; our mode7 + CRT shaders),
  else his Direct3D 11 (Enhanced shares its device). Switching across needs a restart (toasts say so): Enhanced on
  the GPU renderer shows Original; Remaster on D3D11 works without the CRT (Window::make_renderer / made_renderer).
- CAPTURE: remaster.cpp reads the game through remaster::Bus (commit 522db45; t2k.exe unchanged, --rmshot shots
  byte-identical). Native: src/t2kn_remaster.cpp (bus on GameMemory, CRY16ToRGB32 from decode_jaguar_colour; built
  with REMASTER_NATIVE) + GameMemory::gpu_capture, called by submit_gpu_draw before each GPU program (true = ours,
  not run; finish_gpu_work keeps the timing). Identity: caller = a hash of the C++ call site (std::source_location,
  0x01xxxxxx, never a ROM address) unless remaster needs the exact one: GameMemory::CallerScope at title logo
  ($807294), credits yak ($807104), "Excellent" ($807152), Game Over ($803CAA), psycho sphere wwear ($806276),
  power-up rings opupring ($80768C / $8076EA) and prloo ($807624); rex sprites from the object's draw_vex entry
  (5 draw_pixex $807538, 6 mpixex $807900, 7 doneup $807344, 15 dmup $80787C; solids 9 = draw_pixex). Object =
  GameMemory::draw_object (set in draw_object_list and draw_solid); draw_vex / draw_solid = the table index.
- PUBLISH: CartridgeOutput::before_scan / after_scan around the vertical blank's scan (Original only): before sets
  GameMemory::scan_skip (screen3 HUD rows when the HUD layer shows; play buffers $100000-$169000 while our feedback
  shows - as vjOPSkip in t2k.exe), after = remaster::AfterFrame with SetPictureOfThisFrame(true). Blend t = wall
  time since the last scan / the gap between scans. Window: src/t2kn_view.cpp (ported from main.cpp's present -
  keep the two alike).
- Drawing copies (scene_ / drawing_ for Enhanced pictures, present_history) get gpu_capture = nullptr; Enhanced
  never calls the scan hooks, so sample_input detaches the capture when Graphics isn't Remaster.
- CHECKS: attract + demo + a state in play (16:9 window): web, claw, shots, particles, HUD at the corner, Top Guns
  web, credits yak + ring all drawn by ours. CPU over 50 s of game (attract): Original 7.0 s, Enhanced 16.5 s,
  Remaster 6.0 s. ctest 6/6. NOT yet compared side by side with t2k.exe frame for frame; not checked: bonus rounds,
  every screen effect, two players.
- TEST SWITCHES: T2KN_WINSHOT=N:f.bmp,... (the window after N vertical blanks; any Graphics), T2KN_WINDOW=WxH;
  t2kn_state_test with T2KN_STATE_WRITE=dir keeps its states (dir/at<S>.state; scene 7 = play) - copy one to
  <userdata>\states\t2kn_slot1.state and start with T2KN_STATE_TEST=0.5:load to look at play.

### Native T2K: frame-time spikes (2026-12-08)
- OWNER: big frame-time spikes "when there's a big text effect with lots of particles" (Enhanced + Remaster), and
  slow pictures on the Remaster title with CRT. A state played twice in one run was smooth the second time: FIRST-USE
  costs. Profiled (T2KN_SAMPLE): the slow pictures sat in SDL_SetRenderTarget -> the D3D12 driver allocating
  (CreateAllocation) and waiting on the GPU.
- CAUSE: SDL's GPU renderer flushes its queue at every render target change (our pictures: 20-90 a picture), and each
  flush uploaded its vertices CYCLING the whole vertex buffer - a fresh copy per flush - and a flush bigger than any
  before released all copies and started again at exactly that size. FIX: third_party/patches/sdl/0001 (applied by
  tools/get_third_party.sh): flushes append within one buffer per command buffer, cycled once, grown by doubling.
  After: the owner's powerup state 0 draw spikes (was 40-63 ms pictures), the title with CRT++ 0 pictures over 20 ms
  (worst 9.6; was 11-21 up to 30 ms). ctest + smoke test pass (every SDL GPU program uses it).
- A first try, black warm-up pictures that grew SDL's buffers (one huge vertex batch, 1200 target changes) RESET THE
  GPU DEVICE (0x887A0007; owner had to clear error boxes): each flush took a full copy of an ~11 MB buffer. Removed.
  Kept: t2kn_gpu WarmPipelines (one tiny draw of every shader x blend mode at start; T2KN_NO_WARMUP=1 skips).
- Also: TakePicture reuses a free picture of the same size first; the scan maps are a ring per width; the scan's
  render states are capped (states unused for 512 scans go past 256).
- "SUPERZAPPER RECHARGE" after a bonus round: NOT a stall (an earlier frame log skipped plain pictures): for ~8
  pictures his engine shows the plain Jaguar picture (no hi-res page yet at the start of play); his D3D11 does the same.
- TEST SWITCHES: T2KN_FRAMETIMES=1 (or =MS, the threshold; default 20) logs slow pictures with game / present (crt,
  flip) and the back end's time per kind, render target changes, textures freed / states made; T2KN_SAMPLE=from:to
  (SDL seconds, the frame log's clock) samples the main thread's stack each ms and reports the longest gap between
  pictures in the window (needs build\t2k_native.pdb: built with -g -gcodeview); T2KN_NO_VSYNC_TEST=1.
  --quit-after counts GAME time, which jumps when a state loads (the owner's states: ~230 s).
- "EXCELLENT" ON COLLECTING A POWERUP (owner's save, logs\owner_tri3; both Enhanced and Remaster): 3 pictures of
  30-37 ms at 1080p, every time. Cause: his scanout puts a see-through hi-res object (the 16-bit Excellent sprite) on
  the GPU as a "layered" cell {under, over} - but only one deep: where it lands on a cell already layered ("2 MORE
  FOR WARP") NativeBuffers::composite fell back to resolve_all = read every page back (21 ms, 2/3 of it CPU: merge
  + the surface clear) and blend on the CPU. Fixed: composite accepts a layered cell underneath (at most 4 deep),
  scan_gpu writes the chain (under may point at another {under, over}), t2kn_scan.frag.hlsl walks it. Pictures
  identical to the readback path (difference 0, three moments); no read at that moment now. Only for a renderer
  that says TriangleRasterizer::nested_layers() (ours): his D3D11 scan shader reads one level, so with
  t2k_enhanced_d3d11=1 the old readback stays (unchanged behaviour).
  WRONG FIRST GUESS: an "offset" (CRY add) blend - the stack sampler named composite; a counter per branch showed
  the real branch. Lesson: tag the callers (return address in resolve) before building a fix.

## Recipes and lessons

### Porting recipe (learned on Tempest 2000, 2026-11-09; for Defender 2000 and later)
Finding things
- Survey first: --gpulog over a long run (attract + play + a scripted route), grouped by caller / module / mode / frame
  range; map callers to routines with reference/t2k.sym. A timeline contact sheet (--shot every N frames, a grid) shows
  which screen each range is. --peek / --poke (RAM long / word) and RM_TRACE (published scene per frame) for state.
- What draws a thing is often not what it looks like: the "dash lattice" was zoom text, the HUD is an OP overlay
  (screen3) not a GPU draw, the tunnel is two point routines, the bonus ground grid a starfield. Check the picture
  with the remaster ON (only uncaptured pixels remain) to see what is left.
- Read the GPU routine fully before porting; copy its integer set-up exactly (fmult / sdiv / >> 7 / table bytes) and
  its quirks (psphere steps its phase twice, texter's shrink hack keeps the narrower width, vect3d ends a list on a
  zero vertex BYTE). Cheats / test routes come from the 68K source (pad masks, flags like chenable / warpy).
Verifying
- Same run, GPU vs ours: RM_NOSKIP + RM_OURS + --rmshot, tools/side_by_side.py, and a red / green pixel overlay for
  exact positions. Window-only effects (feedback, ripple, mode7) need --state + --winshot comparisons against
  --set=native=1 (Original mode). Feedback chains need a state from BEFORE they start.
- Always test the path back (play -> quit to title), not just boot -> play; and run-ahead consistency
  (--runahead=2 picture == plain + 2 frames, byte-identical).
Architecture that worked
- Capture at gpurun, skip the GPU for captured modes into the play buffers, draw natively in window space; the core's
  picture over ours with black see-through. Interpolate captured inputs; hidden run-ahead frames rewind ALL host state.
- Screens the game builds by feedback (scar), full-screen warps (ripple, mode7) or the blitter: take over the
  full-overwrite op, keep our own window-sized feedback texture, and have the core's OP skip the stale buffers
  (vjOPSkip ranges); gate other takeovers (text, sprites) on "this buffer's background is ours".
- Overlays (HUD) as our own layer: skip the OP object in the core rather than masking pixels (masking leaves holes);
  move content clusters to the corners, never fixed zones.
- Emulated GPU / blitter work is nearly free: render-paced screens run too fast; pace them by holding the 68K in
  gpuwait (host port), measured against the hardware's look (BigPEmu as the owner's reference).
- Extending to wide screens: the game's world usually exists past 4:3 (widen culls); clipped textures can tile
  mirrored (wrap addressing); far / minified lines need mip levels and a fade.
- Small custom shaders (HLSL -> DXIL, tools/build_shaders.py) for CRY-style dimming (subtract from the brightest
  channel, keep hue) - multiplying or subtracting RGB looks wrong.
Working with the owner
- They test in the window and report with screenshots / save states (copy slotN.state to logs\ first); every tunable
  look gets a menu slider with a sensible default; "Original mode" must turn everything off.
Tooling pitfalls (cost time today)
- Inline python / heredocs mangle backslashes (\n): write edit scripts with Write and run python -I <file>.
- From bash give the exe forward-slash paths; check file times when a fix "shows no change" (stale screenshots).
- Headless runs keep only the LAST --savestate; window runs over ~100 s need the timeout raised.

### Lessons (2026-11-15)
- Vita3K core: system\vita3k\storage_location.txt names the folder the core last used; a core started with another
  system folder MOVES the data from there. A copied system\vita3k must not carry that file (package_collection.ps1
  leaves it out) - a test run from dist\ once moved build\system\vita3k away (reinstalled from vita_firmware\).
- Tempest 4000 (Steam 688140, 32-bit, DXGI): its start-up video-mode dialog (resource 130) always runs and its
  mode list keeps only the first 256 DXGI modes (no 4K @ 120 on a big monitor). src\t4k\xinput_proxy.cpp
  (tools\build_t4k_helper.bat -> build\t4k\xinput1_4.dll / xinput1_3.dll, next to Win10\ / Win7-8\
  Tempest4000.exe; Steam runs Win7-8 here) hooks DialogBoxParamW, picks the desktop mode, rewrites the chosen
  entry of the game's mode table (found by matching the whole list) to the desktop mode, presses Start Game during
  WM_INITDIALOG. Verified: 3840x2160 @ 120 full screen. Deck: WINEDLLOVERRIDES="xinput1_3,xinput1_4=n,b" bash -c
  'exec "${@/Win10/Win7-8}"' -- %command% (2026-11-17: no music on the Deck - Proton = "Windows 10" launch entry, whose
  music is xWMA only (Win10\Assets\Sounds\Tracks_xwma); Win7-8 has Tracks_adpcm WAVs; the launcher checks for "Win7-8").
  Owner: still no music with Win7-8 alone - that build plays Tracks_xwma whenever the folder exists (ProtonDB:
  protondb.com/app/688140). Now PrepareT4K under Wine renames Win7-8\Assets\Sounds\Tracks_xwma -> Tracks_xwma.proton-off
  (then it plays Tracks_adpcm). Owner verified on the Deck 2026-11-17: music plays ("worked flawlessly").

### Lessons (2026-11-09)
- From bash, give the exe forward-slash paths (logs/x.bmp): a quoted backslash scratchpad path silently failed to
  write AND to delete, so I re-read stale screenshots for three rounds. Check file times when a fix shows no change.
- Menu tests: --menu / --menu=all open the Back menu at start (all sections), --winshot then counts presents.
- Emulated GPU / blitter work is near free: screens paced on render completion (melt, ripple) run too fast. Measure
  with a timeline contact sheet (--shot every N frames) and a brightness curve, fix with host pacing (gpuwait hold).
- Heavy (menu) screens can't afford run-ahead: check real-time cost per screen (headless fps with --runahead).
- Capture lists only refresh when the game clears with the GPU: screens drawn another way (blitter menus) leave
  stale lists, so anything keyed off "what we captured" needs a staleness check. Tell play from menus by the HUD
  overlay object (beasties+64 ObType 8/7) plus mainloop_routine == draw_objects; test the path play -> quit to
  title too (mainloop_routine is not reset), not just boot -> play.
- Run-ahead needs ALL host-side state rewound, not just the core's: our hooks keep state (t2k stick ramp, the
  $DFFC00 port area in jagMemSpace, which the core's state does not include; remaster capture lists). Test it as:
  run-ahead picture at f == plain run at f + N, audio and --trace byte-identical.
- Interpolate the captured INPUTS (camera-relative positions, angles), not projected output; keep headless at t = 1
  so the GPU-vs-ours checks stay exact. Angles need a fractional sine (SinT).
- Only take over rex calls from the draw_vex object routines (by caller range): the title / yak / level-select
  rex calls draw over backgrounds we don't capture, and skipping them there would hide them.
- The game's world exists beyond the 4:3 frame (web, enemies, stars): wide screens only needed the culls widened.
- Image previews may be scaled (e.g. 1.02x): measure offsets with tools (fit_origin.py), not by eye.
- Tools: tools/side_by_side.py (original | ours, crop), tools/check_interp.py, RM_T=<t>, --runahead=N,
  --aspect=W:H, --winsize=WxH.

### Lessons (2026-11-08)
- Verify each native primitive against the GPU in the SAME run: skipping GPU work shifts main-loop timing, so
  remaster-on and remaster-off runs drift apart (claw animation frames differ) and side-by-sides across runs mislead.
- The picture for a frame shows the buffer that was cscreen at the end of the PREVIOUS frame (one-frame lag).
- Intensity bytes: vect3d / pixels = (value >> 16) of the blitter I3 form; polyo2d intensity words are $xx00
  (byte = word >> 8); web3d bright = r0, far = r0 / 4.
- Read the .gas routine fully before porting; "comments say X" was wrong twice (llama mode list, warp streaks).
- When the owner reports a visual bug with a save state: copy build\userdata\states\slotN.state into logs\ and
  test from the copy (--loadstate=1:<file> headless, --state=<file> --winshot=N:<bmp> in the window).
- Python edit scripts with backslashes: write them with the Write tool (Bash heredocs mangle \n here); cmd won't
  run exes from the current folder (use full paths).

### Defender 2000 renderer: moved to C:/LlamatronRecomp/D2K.md (2026-11-22)

## Keyboard bindings (2026-12-04)

A player asked for keyboard controls. Every collection program (T2K, T3K, arcade Tempest, TxK, the TxK PC beta
helper) now has CONTROLS > Keyboard in its menu: Move left / right / up / down + every game function, "press a key"
(A / Enter, then the key; pressing a bound key again removes it; Esc cancels), "Reset keys to defaults". Shared code:
controls:: (settings key_<function> = "Z, Return", key_move_left ...; SDL key names). Held() reports keys as bits
16 + function, so every game's existing FnHeld code takes them like bound buttons; DirHeld gives the movement keys.
Defaults = the fixed keys each game had before (T2K Z / X / C / O / P+Enter, V camera new; T81 Z / X / 1 / 5; TxK
Z / X / A / S / Q / W / Enter / Tab; T3K Z / X / J / I / K / L / Q / E / Enter / Tab, V camera new; PC beta as TxK).
Fixed: arrows / Enter / Esc in the menus (Esc can't be bound), T2K numpad = Jaguar keypad, the F-key hotkeys. The PC
beta helper has no SDL window: its keys come from GetAsyncKeyState (SDL scancode -> VK table) while one of the game's
windows has the focus. Space Giraffe / Tempest 4000: not touched (their own keyboard settings).
Tests: CONTROLS_TEST_KEYS="F" (keys read as held, no focus needed) + CONTROLS_TEST_MS=from-to[/period] (ms since SDL
start; with a period: pressed for to - from every period). Window runs only (headless runs take scripted input only).
Checked: T81 coin rebound to F -> CREDITS 1; T2K fire rebound to F -> into a game; T3K A rebound to F -> Choose
starting level; TxK Enter -> into a game; PC beta Z alone -> into a game (its getenv must run at helper start: the
game empties the environment later). Menus: logs\kmenu_*. Pitfalls: T2K's settings file is settings.txt (not
t2k_settings.txt); `cmd //c build.bat` from bash silently builds nothing (use PowerShell `cmd /c C:\Tempest2k\build.bat`).

## Session history (CLAUDE.md "Where we are" up to 2026-12-09, moved here 2026-12-11)
- 2026-12-09 (latest): **T4K spinner / mouse** in its helper (owner): mouse X turns the claw (64 counts a lane,
  patched claw step), left fire / middle Superzapper / right jump via XInput; launcher TEMPEST 4000 settings ->
  t4k_helper.txt. NOTES.md "T4K spinner / mouse". Checked by script; owner to try by hand (real mouse / spinner, Deck).
  Play folder refreshed: launcher (.2026-12-09m.bak) + Tempest 4000 helper DLLs / README (.2026-12-09.bak).
  Then: the owner's trackpad did nothing (the game replaces its first window) - every window hooked now; owner's
  swipe moved the claw. Play folder helper DLLs refreshed again (.2026-12-09b.bak).
  Then: "Top speed" setting (15-90 lanes/s, default 45, or Uncapped) + the claw wrapped by the helper on closed
  webs (it went below lane 0 with the mouse alone). Play folder launcher + helper refreshed (.2026-12-09n / c.bak).
  Then: mouse buttons remappable (launcher, 5 buttons: fire / jump / zap / pause / menu / nothing) + "Skip the
  Atari video" (MFPCreateMediaPlayer failed on purpose). Play folder refreshed (.2026-12-09o / d.bak).
- 2026-12-09 (late night): Frogacuda's small patch (logs\frog_patch6\frog.diff) applied as sent: game-over swirl
  drawn like the title logo (smooth, was blocky / doubled), mouse in bonus rounds (relative mode; L = down, R = up),
  Direct analog stick = thrust in bonus rounds (steering slider hidden then), psychedelic bonus feedback preview.
  Title / play / bonus pictures identical; state test passes. Not tried: mouse, Direct analog bonus, psychedelic bonus.
  Play folder t2k_native refreshed (.2026-12-09i.bak).
  Then: paused + Option (triangle) = back to title crashed ("Unexpected pause during meltovision": the melt started
  paused) - leave_pause() first (frame_interrupt.cpp). Test switch T2KN_PRESS=R:fn,... (fire/jump/zap/option/pause). Play
  folder t2k_native refreshed (.2026-12-09j.bak).
  Zip for Frogacuda: dist\T2K-Native-for-Frogacuda-v6-2026-12-09.zip (his patch + pause fix + TEMPEST 2500; built
  from the zip; not sent by us).
  Then: the claw STEERS the light synth (owner): its left / right movement = the VLM's d-pad (interactor, VLM mode;
  vlm_layer.h steers_vertically: 1-7 / 1-9 get it as up / down). Probe: 34 of 81 effects follow the d-pad, nearly all
  left / right only (logs\vlm_steer). Test switches T2KN_VLM_EFFECT=B-E, T2KN_PRESS R-E:left / right.
  NOTE: plain native never runs the light synth now - test it with --t2500.
  Then (owner): "Web translucency" slider in TEMPEST 2500 (t2k_web_clear, default 30%: the web role's fill darker) and
  a black hole while leaving a web (routine departure / hyperspace -> layer.warping; draw_vlm: edges kept, the picture
  drawn straight in; the owner rejected a zoom-out, a swirl and a clean smear: now radius^(1-0.5p) to the screen edge,
  unsmoothed VLM pixels, 2.5 s ramp). Play folder t2k_native refreshed (.2026-12-09k.bak).
  Then (owner): the warp held through the arrival flash, then slams back in 0.3 s with a small overshoot (bend < 0 =
  bulge); light synth kept up through the arrival (routine 0x80d518). Warp: departure ~3 s, hyperspace ~3 s, arrival
  ~6 s (refresh 595 / 778 / 957 / 1317 in the ud_d3d_deckcfg save). Play folder refreshed (.2026-12-09l.bak). The save in ud_d3d_deckcfg reaches
  its level end ~15 s after loading (refresh ~800).
- 2026-12-09 (night): **T2.5K first try** (PLAN.md "T2point5K plan" FIRST TRY): Lightsynth's native VLM (src/vlm) in
  place of the Remaster stars, menu "Light synth (VLM-1)". Play folder t2k_native refreshed (.2026-12-09f.bak) +
  game\VirtualLightMachine.jag added (from C:\Lightsynth). Owner to try on the Deck (VLM thread cost unmeasured).
  Owner: "unbearably sick" -> Y rerolls, no VLM in bonus rounds, random effect each level, veto list (bank 9 in
  minus 9-5 / 9-6 - assumed, owner to confirm). Play folder refreshed (.2026-12-09g.bak).
  Zip for Frogacuda: dist\T2K-Native-for-Frogacuda-v5-T2point5K-2026-12-09.zip (+ src\vlm, diff since zip 4;
  built from the zip; not sent by us).
  Then TEMPEST 2500 = the launcher's 3rd T2K choice (t2k_native --t2500), credit "FROGACUDA AND JEDEYESNIV" on
  native + 2500 (owner). Play folder launcher + t2k_native refreshed (.2026-12-09h.bak).
  2026-12-12 (owner): its launcher art = the T2K cover in lurid neon (reds -> magenta, yellows -> acid green, blues ->
  cyan, greys deep violet, a bloom) with its own logo "TEMPEST 2500 / or Space Horse" (Arial Black + Segoe Script
  gradients) over the cover's old one: tools/t2500_art.py <repo> [--preview: sheet of 4 colourings in
  logs\t2500_art] -> art\panels\t2500.png + t2500_logo.png (entry art "t2500"; packaged). Title "TEMPEST 2500, OR
  SPACE HORSE" (the STARTING line); the version line stays "TEMPEST 2500".
- 2.0 prep (2026-12-12): README "2.0 highlights" at the top (TxK PC beta too: owner, though it shipped in 1.5.0) (native T2K, TEMPEST 2500 "a brand new user mod", spinner /
  mouse in every Tempest, fixes / QoL), per-game spinner / mouse lines; release README.txt gained SPINNER / MOUSE.
  YouTube thumbnail: tools/youtube_thumbnail.py -> art\youtube\thumbnail_2.0_1280x720.png / .jpg + 1920x1080 (art\
  not in git; steam_art.py's title / pixel font / framed covers, TEMPEST 2500's cover in front, a neon "2.0").
- 2026-12-09 (evening): Deck game step: T2KN_SAMPLE profiler (PLAN.md "DECK GAME STEP"; exe + pdb in logs\deck_sample),
  title scan -35% CPU; Deck sample 1 -> scan_gpu table in 3 bands; sample 2 (title 70-80, play ~90, level select heavy)
  -> frame scan pixels on 3 threads. Play folder t2k_native refreshed (.2026-12-09e.bak; symbols logs\deck_sample3).
  Deck sample 3: owner "Gameplay is super solid now", title 70-80 (fine) - Deck CPU work done for now.
  Zip for Frogacuda: dist\T2K-Native-for-Frogacuda-v4-2026-12-09.zip (exe + t2k_d3dcompiler.dll + source with a
  standalone CMakeLists, built from the zip; diff vs frog-t2k-v3; not sent by us).
- 2026-12-09 (later): owner's Deck report on v3 -> fixed the DXVK crash (one ClearView of ~1900 rects on a light page;
  reproduced with logs\dxvk_run) + HUD pyramids after a load (3 then 4); 192-cell history strip dropped; 5 old logs kept.
  Play folder t2k_native refreshed (.2026-12-09b.bak). Open: the Deck's game step 13-15 ms (CPU; PLAN.md "DECK REPORT").
- 2026-12-09: **Native T2K version 3** from Frogacuda (no page MSAA, one wide page) merged with our fixes put back
  (branch frog-t2k-v3 = as received; PLAN.md "FROGACUDA'S AA FIX"). Pictures = the previous build; GPU 15-35% less.
  Play folder t2k_native refreshed (.2026-12-09.bak); owner to try on the Deck. Tell Frog: overlay margin bug, title
  192-cell strip. Untested: Melt-O-Vision, options-menu warp, ultrawide.
- 2026-12-08 (late night): Deck GPU work done for now (owner: "largely holds 90 in gameplay"): nearest page scale,
  narrow side pages, half-scale light layer, layered CRT++ at 1280x800 (PLAN.md "DECK LOG 3 / 4"; the sync GPU timer
  slows the game - judge speed without it). Play folder t2k_native refreshed (.2026-12-08q.bak). Zip for Frogacuda:
  dist\T2K-Native-for-Frogacuda-v3-2026-12-08.zip (not sent by us).
  Then: Deck bonus clouds missing / rings fading = Proton's own HLSL compiler -> Microsoft's d3dcompiler_47 shipped as
  t2k_d3dcompiler.dll (app/shader_compiler.h; owner: clouds work). A Deck crash (bonus failed far in, after a score) not
  reproduced: crash report in the log (crash_report.h). Play folder: exe .2026-12-08s.bak + the dll. Zip v3 lacks both.
- 2026-12-08 (night): native T2K slow on the Deck (GPU-bound: Remaster ~50 fps, CRT++ 30-40). Cost = 4x-MSAA page
  copies / resolves, not drawing (PLAN.md "STEAM DECK"). Light pages without MSAA + "Antialiasing (next start)"
  setting (Off = a third less GPU, looks the same); T2KN_GPU_TIMES=sync timer. Deck log 1 -> copies skip erased
  rows + CRT pre-passes (PLAN.md "DECK LOG 1"). Play folder t2k_native refreshed
  (.2026-12-08p.bak = the one before; older .bak files cleaned out, owner); waiting for the owner's Deck log 2.
- 2026-12-08 (late): NEXT BIG IDEA **T2point5K** ("Tempest 2.5K"): native T2K with Lightsynth's native VLM in
  place of the starfield, to T2K's own music (PLAN.md "T2point5K plan"). Zip of native T2K v2 + source for
  Frogacuda made: dist\T2K-Native-for-Frogacuda-v2-2026-12-08.zip (not sent by us). Render resolution setting added.
- 2026-12-08 (evening): **Native T2K version 2** from Frogacuda merged (owner: take it whole). His Direct3D 11
  renderer now draws Original / Enhanced / Remaster + CRT (our SDL GPU back end for t2k_native retired; Linux via
  Proton's DXVK). Branch frog-t2k-v2 = as received (he built on our d4f2048). Fixed on merge: bonus ring + melt
  crash (his melt copy unmapped the open text layer). Wide-view fixes after (bursts, bonus clouds, top band, Remaster title wide). Play folder refreshed (t2k_native .2026-12-08m.bak; + end-of-bonus Excellent zoom on the GPU, was ~15 fps at 4K); owner playing it ("looking and playing great"). Later fixes: CRT+/CRT++ glow as crt.cpp's (was far too bright), Excellent hitch (nested layers in his scan shader), smooth warp pyramids after a load, no line beside stars, owner's Remaster CRT++ tune = T2K defaults (crt_menu::Default), Bonus round steering slider (50%) + Bonus round height in native, Frog's ground fix. Tell Frogacuda: ring crash, glow, nested layers, star clamp. PLAN.md "Native T2K:
  version 2 merged".
- 2026-12-08: **Native T2K** - Frogacuda sent his native Tempest 2000 (source; no repo of his yet). In as
  t2k_native.exe beside the emulated t2k.exe (owner: alongside, a launcher option: UP / DOWN = JAGUAR / NATIVE).
  **Save states** added (exact replay, ctest t2kn_state). **Graphics: Remaster** (ours) added beside Enhanced /
  Original (NOTES.md "Native T2K: our remaster renderer"; CRT included). Next (owner's order): our T2K settings
  (bonus height, ...); compare Remaster with t2k.exe screen by screen (bonus rounds, effects). Also 2026-12-08: T3K "Spinner / mouse direction" setting (a player: backwards). Not released.
- 2026-12-07 (late night, after v1.7.2): **Vulkan (SPIR-V) shaders** for every shader (T3K, T2K / T81 CRT): Direct3D
  12 first, Vulkan when it can't start (TEMPEST_GPU=vulkan: Vulkan first); for the Flip 2 player (begin_boot_worker =
  no Direct3D 12) and Linux / ARM generally. Frogacuda's Android T3K showed the way. NOTES.md "Vulkan (SPIR-V)
  shaders". **v1.7.3 released** (pushed); play folder refreshed (5 exes, .2026-12-07f.bak). Waiting for the Flip 2
  player's report; owner to try TEMPEST_GPU=vulkan on the Deck (performance vs Direct3D 12 via vkd3d-proton).
- 2026-12-07 (night, after v1.7.1): **v1.7.2 released** (latest): T3K start-up failures name their step (message box
  too) for a player whose T3K exits silently on a Retroid Pocket Flip 2 (ROCKNIX / FEX / DXVK). Waiting for their step
  (NOTES.md "T3K start-up failures name their step"). Pushed.
- 2026-12-07 (night, last): **v1.7.1 released**: Tempest 4000 HUD keeps its 16:9 layout on 16:10 (all four
  warp gems fit), play area at the game's own size; owner tested on the Deck ("all good"). Pushed.
- 2026-12-07 (late night): Tempest 4000 helper: on screens narrower than 16:9 the OVERLAY (title text, HUD - views 4 +
  5) keeps the 16:9 width, the play area keeps the game's own size (the Deck's 16:10 cut the 4th warp gem off; owner,
  after trying the 16:9 width on everything: "zoomed out ... the HUD should be our key"). NOTES.md "T4K 16:9 width".
  Owner tested on the Deck. Play folder helper refreshed (.2026-12-07b.bak). Released in v1.7.1.
- 2026-12-07 (night): **v1.7.0 released**: arcade Tempest + Tubes spinner / mouse; TxK PC beta states after
  a restart, Vita warps (drift), rings round at the Vita's pace (speed, steering, spin), green path camera. Pushed.
- 2026-12-07 (late): Tempest arcade + Tubes (t81.exe): mouse / USB spinner controls, as T2K (NOTES.md "T81 spinner /
  mouse": the game reads a 4-bit counter, so at most 7 units a frame). Play folder t81.exe refreshed; play folder
  cleaned of old .bak files (owner) first.
- 2026-12-07 (evening): TxK PC beta, owner's feedback on the warp / bonus build: warp DRIFT added (the stick fights
  you; "PS Vita without the drift" choice) and the GREEN PATH CAMERA moved off the tube wall towards the axis (own
  look-at hook; 3 choices). NOTES.md "WARP DRIFT", "GREEN PATH CAMERA". Play folder helper refreshed
  (.2026-12-07c.bak); owner to try both by hand. Then: rings steering numbers as the Vita's (NOTES.md "RINGS VITA
  vs PC"; play folder .2026-12-07d.bak); only 2 bonus kinds exist. Then the rings round at the Vita's pace
  (forward 0.14, spin step 5x; same 8 courses as the Vita; NOTES.md "RINGS COURSES"; play folder .2026-12-07e.bak).
- 2026-12-07: TxK PC beta (a player's report): save states refused after a restart fixed (start-up check too strict;
  owner-verified), Vita-style warp steering (inverted + inertia) and rings up / down, bonus failure message fixed,
  test menu "Start a bonus round". NOTES.md "STATE REFUSED ..." and "TxK PC BETA: WARP AND BONUS ROUNDS". Play folder
  helper refreshed; committed (not pushed, not released); owner to test the warp feel by hand. Open: rings HUD markers /
  spinning rings / empty-space points (need a Vita comparison).
- 2026-12-06 (night): **v1.6.5 released**: sound fixes. T2K: the real-time queue ran dry every few seconds
  (crackle; a Mac / CrossOver player's report) - src/audio_pace.cpp keeps a 30 ms cushion by nudging playback speed
  (owner: "remarkably better"); T3K: same cushion + each music track's opening read decoded ahead in the background
  (the level-start gap; byte-identical, ctest t3k_disc_warm). T2K spawn dots default 2.5 (owner). NOTES.md "T2K sound
  underruns", "T3K level-start sound gap". Play folder t2k.exe + t3k.exe refreshed (.2026-12-06c.bak). Native T2K
  reassessed (25-40 sessions; benefits arrive late): waiting on the owner's Deck capture (NOTES.md "WHERE THE TIME
  GOES"). mwenge's book: memory tempest-vs-tempest-book (samtab sound table pp. 302-305).
- 2026-12-06 (evening): **v1.6.4 released**: T2K bonus round "up/down locks up" report = the original game's height limit (pushing past
  +-40 stops you; arrows / coasting go further). Owner + player then chose a setting: GAME > "Bonus round height"
  Original (default) / Full range (+-120; measured). Also fixed: 7-8 lives pulled the warp pyramids to mid-screen
  in wide windows (HUD corners grouped per row band); the bonus round's ceiling / ground is a ribbon with edges as
  the original again (was a wide repeating layer; REMASTER.md Step 14). Owner tested by hand
  ("works well"); play folder t2k.exe refreshed (.2026-12-06b.bak).
  NOTES.md "T2K bonus round height", "T2K HUD corners".
- 2026-12-06 (afternoon): **v1.6.3 released**: TxK PC beta VR with a PSVR2 via SteamVR (sRGB-only swap
  chains: the launcher retries with Frogacuda's TXK_OPENXR_SRGB=1 and remembers it, userdata\txk_pc_vr.txt) +
  PlayStation pads in VR (helper g_vr_pads; owner tested the DualSense on that path with TXKPC_TEST_VR=1). NOTES.md
  "VR WITH A PSVR2" / "VR PADS". The player's own retest of v1.6.3 not in yet. Maybe tell Frogacuda (issue on his repo).
  Play folder launcher + txkpc helper refreshed (.2026-12-06.bak).
- 2026-12-06: **v1.6.2 released**: T2K spinner / mouse controls with the pad (NOTES.md "T2K spinner /
  mouse"; owner tested with a mouse); T3K NOSDAFLOSSIE (level 129) password no longer stops the game (NOTES.md
  "T3K NOSDAFLOSSIE crash"; owner tested). Play folder t2k.exe + t3k.exe refreshed (.2026-12-06.bak).
- 2026-12-05: **v1.6.1 released**: T3K sound no longer stays late after a freeze (queued audio capped at
  100 ms; a player at levels 70-80; NOTES.md "T3K audio late after a freeze"); TxK PC beta player name + level select
  only levels reached. Space Giraffe report (#17, Windows 11, fresh install): likely the DirectX 9 first-run setup
  (d3dx9_40.dll) hidden behind the launcher - waiting on the player; the launch option is Deck-only. Play folder
  t3k.exe refreshed.
- 2026-12-04 (evening): **v1.6.0 released**: **keyboard bindings in every collection game** (CONTROLS >
  Keyboard; controls:: keys + test switch CONTROLS_TEST_KEYS; NOTES.md "Keyboard bindings"); TxK PC beta camera (NOTES.md
  "TXK PC BETA CAMERA" .. "HOLD"): PS Vita camera (the demo's -0.2 eye offset out), FOV 35-80 (default 40, owner's) also
  on the d-pad in play, claw kept 5% from the edges (soft, gliding), HUD 10% from the edges at any FOV, hold = the
  game's LT (its LB is a second Start). Owner tests camera feel on level 5 by hand. Play folder refreshed.
- 2026-12-04: **v1.5.0 released**: **TxK 2015 PC beta** (Frogacuda's gift, SHIPPED in the release; NOTES.md
  "TxK 2015 PC beta" and after): the Jan 2015 TxK VR demo + his TxKLauncher in `TxK VR Demo\` (gitignored), UP / DOWN
  on TxK (PC BETA; PC BETA VR with an OpenXR runtime - untested). Our helper (src\txkpc, xinput1_3.dll): menu on Back
  (its Back on LB), bindings, volume, save states with music (arena.h), camera follow, PlayStation pads, Steam Input
  (import -> internal function), Deck (Wine AppDefaults DllOverrides). Own tile art (txk_pc.png), credit line + X opens
  his repo. Also: T81 spinner only reversed in play, Tempest Tubes on the launcher tile; SG / T4K own copies under
  Proton via registry. Play folder refreshed. Untested: VR, a state loaded after a reboot.
- 2026-12-03: **v1.4.2 released**: TxK performance (surface sync off, GPU present, --perf; NOTES.md "TxK
  performance"), no shader notice, Vulkan held; arcade Tempest spinner direction; T3K pad buttons in Mouse mode,
  Aspect ratio Auto (default) + 16:10; held-button lag report not reproduced (T3K_HOLD_BUTTONS). Play folder
  refreshed (5 exes, .2026-12-03.bak).
- 2026-12-02: **v1.4.1 released**: TxK fixes from a player's v1.4.0 report (NOTES.md "TxK prompts follow
  the bindings; junk score rows"): prompts follow bindings + PlayStation names L1 / L2 / R2, core patch 0007 (no junk
  ranking rows), save repair + rename on name change, no default name. Play folder refreshed (txk.exe +
  vita3k_libretro.dll, .bak kept). Wait for the player's report.
- 2026-12-01: **v1.4.0 released**: T3K save states at 120 Hz (archive v2; NOTES.md "T3K save states at 120
  Hz"), remembered furthest level + Start level setting, Invulnerable cheat, the bonus round ending at once fixed; T2K
  bonus round "Excellent" shown, enemy spawn dots setting, renderer audit (NOTES.md "AUDIT 2026-12-01"); TxK button
  prompts toggle + player name. Play folder refreshed + cleaned (no .bak left). Next big idea: VLM-1 mode (PLAN.md).
- 2026-11-30: **v1.3.3 released**: skips macOS "._" files beside the game files (a player's Deck: T2K red
  screen; NOTES.md "macOS ._ files") + T3K mouse / trackpad with the pad; play folder refreshed. Wait for his report.
- 2026-11-29: **v1.3.2 released** (v1.3.1 earlier the same day): T3K Camera view "Close" (LB; NOTES.md "T3K camera
  view"), owner: "love it"; play folder refreshed. Next camera step: Follow (PLAN.md "Native T3K: next").
- 2026-11-28: **v1.3.0 released** (native T3K on main, pushed). Native T3K = Frogacuda's reconstruction (initial 2026-11-25,
  stable checkpoint 2026-11-26, final revision R3 2026-11-27; as received = local branches frog-stable / frog-r3). R3
  fixed the leftover web and the bonus rounds (owner tested). His work is finished; T3K is ours from here.
- Done 2026-11-27: T3K nudge assist (a tap = one lane, hold 0.08 s to sweep; owner: "perfect"); the launcher runs
  Space Giraffe / Tempest 4000 copies from outside Steam (Amazon / GOG; untested with a real copy - wait for reports).
- Next (PLAN.md "Native T3K: next"): general performance; the Deck still to update.
