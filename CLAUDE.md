# Tempest Collection on PC (started as "Llamasoft on the Jaguar - Tempest 2000")

Owner's project, started 2026-11-08 (same toolchain and spirit as Llamasoft on the ST, C:\LlamatronRecomp). Goal: the
best version of each game - sharp high-res graphics, high frame rates, Xbox-pad stick controls, QoL; all modes
first-class. Since 2026-11-13 a COLLECTION, all six started from one launcher (build\tempest.exe =
TempestCollection.exe): Tempest (1981 arcade, MAME core), Tempest 2000 (Jaguar, Virtual Jaguar core + our native
renderer), Tempest 3000 (Nuon: Frogacuda's native reconstruction + our GPU renderer), Space Giraffe and Tempest 4000
(the player's own PC copies, patched by small helper DLLs), TxK (PS Vita, Vita3K core).

**Details live elsewhere:** NOTES.md = every feature's findings, measurements, test switches and history (moved out
of this file 2026-11-27; search it before re-deriving anything). PLAN.md = the to-do list and plans ("Native T3K:
next", "Collection status and open items", "Ideas from Frogacuda's native T3K"). REMASTER.md = the T2K renderer.

## Rules
- PUBLIC repo: https://github.com/jedeyesniv-art/Tempest-Collection (origin, main; release v1.0.0). PUSH AND RELEASES
  ONLY WHEN THE OWNER ASKS. Commits use the GitHub no-reply email.
- Never in git or a release: game images / ROMs / BIOS / Vita firmware / save states / owner userdata / dist\ / art\
  source pictures. Jeff Minter has blessed work on these games: game-CODE reconstructions (native T3K) may go in the
  repo; game data never. The Nuance core stays built WITHOUT AOT (the AOT modules are translated game code).
  ONE EXCEPTION (owner, 2026-12-04): the RELEASE ships TxK's 2015 PC beta (`TxK VR Demo\`: the free Jan 2015 demo +
  Frogacuda's TxKLauncher, his gift; his repo carries both) - never in git; the release check allows only that folder,
  as installed (demo hash checked, no uninstall.exe / play files). Credit Frogacuda for it; the launcher links his repo.
- Credit native T3K to **Frogacuda** (never his real name), linking https://github.com/Frogacuda/OpenMinotaur.
- Sources are in the main repo: vendored cores (third_party/virtualjaguar, NuanceResurrection; changes committed here);
  MAME + Vita3K are fetched git clones with our commits as third_party/patches/<core>/*.patch - re-export after a
  new commit in them (package_collection.ps1 warns). Never split cores into separate fork repos (owner was criticised).
- Scripted runs ALWAYS use --userdata=logs\... (never the owner's saves). THE LAUNCHER HAS NO --userdata: it always uses
  the userdata\ beside itself - from the play folder only --shot / LAUNCHER_DRY_URL=1, never a real game start
  (2026-12-04: one started the PC beta in the owner's userdata; cleaned up). Owner bug reports with a save state: copy it
  into logs\ first and test from the copy.
- OWNER'S PLAY FOLDER: C:\JohnGames\TempestCollection (hooked to Steam, played most; the owner copies it to the Deck).
  "Refresh / update the play copy" = copy the changed exes / DLLs from build\ (tempest.exe -> TempestCollection.exe)
  with a dated .bak of each replaced file; NEVER touch its userdata; then a quick run from it with --userdata=logs\...
  dist\TempestCollection is only packaging output.
- Defender 2000 moved to C:\LlamatronRecomp (2026-11-22; D2K.md there). Core fixes in virtualjaguar may belong there too.

## Working here (pitfalls that cost time)
- Python edit scripts: write them with the Write tool and run `python -I <file>` (bash heredocs mangle backslashes).
  README.md is not pure UTF-8 (a cp1252 dash): edit it as latin-1 with newline=''.
- From bash give exes forward-slash paths; check file times when a fix "shows no change" (stale screenshots).
- The exes are GUI programs: capture their stdout with PowerShell Start-Process -RedirectStandardOutput (a plain `>`
  gets nothing). Time a single run before starting a batch; put a timeout on every run; give status in long loops, and
  after 2-3 failed guesses build a measurement instead.
- Ask before spawning subagents (token cost). Window-only bugs hide from headless shots (the owner's real screenshots:
  Videos\Captures).

## Layout (details: NOTES.md "Collection, launcher and build")
- src/launcher.cpp (+ launcher_view / launcher_sound / steam_shortcut / t3k_compress): the launcher. Settings in
  userdata\launcher_settings.txt (Back opens its menu).
- src/main.cpp + host.cpp + t2k*.cpp: t2k.exe (libretro host for Virtual Jaguar, remaster renderer, stick hook).
- src/t3k_main.cpp + src/t3k_runtime/ (game/ = T3K's code reconstructed, original addresses in comments;
  native_live_host.h = the frame loop, input, nudge assist) + t3k_native.cpp (GPU renderer) + t3k_menu.cpp: t3k.exe.
- src/t2k_runtime/ (game/ = Frogacuda's native T2K, app/ = its collection front end, docs/): t2k_native.exe, the
  launcher's T2K "NATIVE" variant (NOTES.md "Native T2K: Frogacuda's reconstruction").
- src/lr_host.cpp: libretro host for DLL cores (t81.exe = MAME tempest_libretro.dll, txk.exe = vita3k_libretro.dll).
- src/sg/d3d9_proxy.cpp, src/t4k/xinput_proxy.cpp: the Space Giraffe / Tempest 4000 helpers (32-bit DLLs).
- Shared: src/menu.cpp (every program's settings menu; a game registers its page), pixfont, crt, controls (remapping),
  settings, volume (even loudness), runlog (--from-launcher logs to userdata\logs\<game>.log).
- third_party/: virtualjaguar, NuanceResurrection (vendored), mame-libretro, vita3k-libretro (clones), SDL 3.4.16,
  libsndfile, strawberry (portable Perl + MinGW for the core builds). reference/tempest2k = mwenge's T2K source.
- Game files (never in git): `Tempest 2000 (1994).jag`, Nuance_067\Tempest 3000.nuz (compressed disc; .iso also read),
  tempest.zip (MAME, merged set), game\PCSB00494 (TxK), vita_firmware\.

## Build / test
- `build.bat` (clang + Ninja in the VS 18 env) -> build\ (tempest.exe, t2k.exe, t3k.exe, t81.exe, txk.exe + tests).
  Cores: tools\build_nuance.bat, tools\build_vita3k.bat, tools/build_mame.sh, tools\build_sg_helper.bat,
  tools\build_t4k_helper.bat, tools\build_txkpc_helper.bat (TxK PC beta menu DLL, 32-bit); shaders: tools/build_shaders.py --spirv-only (HLSL -> src/shaders/<name>.spv + a <name>.spirv.h that #embeds it; SPIR-V needs the DXC release in third_party\dxc; without --spirv-only also <name>.dxil (stripped) + .dxil.h with the SDK's dxc). .gitattributes keeps .dxil / .spv binary.
- `ctest` in build\ (5 T3K tests + t2kn_state; t3k_disc_warm needs the .nuz, skips without). SMOKE TEST before packaging: `python -I tools/smoke_test.py [--only ...] [--dist]` (12 checks incl. t2kn / t2500 play, ~2 min)
  (~1 min; logs/smoke/sheet.png). Its "t3k play" can read 9.8% lit vs its 10% rule on a normal play picture.
- T2K headless: `build\t2k.exe "Tempest 2000 (1994).jag" --headless --frames=N --shot=F:f.bmp --press=F:btn[:len]
  --userdata=logs\ud` (--set=remaster=0 for full pictures). T3K: no headless mode - `t3k.exe --check
  --fine-check-limit=N` plays a scripted game in a small window (~35 s per 600); --menu=all, --winshot=N:f.bmp.
  Launcher: --select=N --press-start --shot=f.bmp, LAUNCHER_DRY_URL=1 (prints what it would start).
  Native T2K: `t2k_native.exe "Tempest 2000 (1994).jag" --userdata=logs\... --quit-after=S` (a window; game seconds),
  T2KN_STATE_TEST=S:save,S:load; ctest t2kn_state (states replay step for step).
- Packaging: tools\package_collection.ps1 [-SkipBuild] -> dist\TempestCollection (the full play folder, never publish);
  -Release -> dist\release + dist\TempestCollection-<date>.zip (no game files; ends with a check that refuses them).

## Where we are (2026-12-11)
- Released: **v2.0.0 (2026-12-12)** (native T2K default, TEMPEST 2500 "or Space Horse", spinner / mouse everywhere;
  README "2.0 highlights"; YouTube thumbnail art\youtube\ via tools/youtube_thumbnail.py). Before it v1.7.3 (2026-12-07).
  Was NEXT then: 2.0. Unreleased since then: native T2K (Frogacuda's port, his v3 + our
  fixes; now the launcher's DEFAULT T2K, Remaster graphics by default - t2k_version / t2k_enhanced defaults, players who
  chose keep theirs), TEMPEST 2500 (native T2K + native VLM-1; needs game\VirtualLightMachine.jag, player-supplied from
  github.com/mwenge/vlm/releases, never shipped - launcher help, README and the release texts say so), T4K spinner /
  mouse (helper + launcher TEMPEST 4000 settings), T3K spinner direction. Owner: publishing native T2K is agreed (worked
  on with Frogacuda, release discussed); credit "Frogacuda and jedeyesniv".
- Owner 2026-12-11: native T2K's reported bugs (top band, bonus clouds cut at the sides, 0.25 s hitch) are all FIXED;
  TEMPEST 2500 vetoes 9-5 / 9-6 confirmed. Launcher fix: a variant's setup help (TEMPEST 2500) was wiped by the general
  game-files check; the status line is hidden while help shows.
- Not tried by hand yet: T4K with a real spinner / the Deck trackpad; native T2K mouse in bonus rounds, Direct analog
  bonus, psychedelic bonus preview; TEMPEST 2500's cost on the Deck.
- Waiting on players: the Flip 2 player (Vulkan); TEMPEST_GPU=vulkan on the Deck; SG / T4K copies outside Steam.
- 2026-12-11 disk cleanup (95 GB -> 6.6 GB): logs\ emptied except top-level test *.state files, the owner_* state
  copies, frog_patch6, deck_sample3, gt\ud_d3d_deckcfg, t4k_savebackup*, txk_research, vlm_steer - other logs\ paths
  in NOTES / PLAN are gone. build_vita3k holds only bin\Release\vita3k_libretro.dll (the next core change = a full
  tools\build_vita3k.bat rebuild). Old build_nuance_* variants and dist\ (but the v6 Frogacuda zip) deleted.
- Play folder REFRESHED 2026-12-11 (all 6 exes, README, licences, SG helper; .2026-12-11.bak; t2k_native also
  .2026-12-11b.bak = today's first copy) and its 29 older .bak files deleted. Found on its test run: TEMPEST 2500
  crashed on EVERY quit since 12-09 (exit 0xC0000005: effects() static freed before the light synth's worker stopped)
  - fixed (vlm_layer.h; 5 clean quits).
- 2026-12-11 (later): smoke test covers native T2K + TEMPEST 2500 (play from power-on by T2KN_PRESS, picture at refresh
  1800; t2500 also needs "light synth: started", a new stderr line); remaster.cpp's dead native-T2K bridge removed
  (REMASTER_NATIVE branches, Bus / SetBus, Capture, SetPictureOfThisFrame); shaders as binary + #embed, DXIL stripped
  (DXIL 96 -> 64 KB, src/shaders 1.16 MB of hex -> 165 KB; SPIR-V byte-identical). Smoke 12/12 on Direct3D 12, T3K +
  menus 5/5 on TEMPEST_GPU=vulkan, ctest 6/6. Play folder refreshed with these (6 exes, .2026-12-11c.bak; each run
  from it with logs userdata: all exit 0).
- 2026-12-12: owner's Steam Controller under Steam Input: T4K mouse buttons dead (Steam diverts our XInputGetState
  export: the game's import now on an internal function, scripted Steam-like test passes) and the launcher lost the pad
  after T4K (SDL never re-scans Steam's returned virtual XInput pad: now polled). NOTES.md "T4K spinner / mouse". Owner
  OWNER-VERIFIED both the same day; play folder refreshed with them (launcher + T4K helper DLLs, .2026-12-12.bak).
- 2026-12-12 (later): TxK spinner / mouse - PC beta (helper: claw step patched at 0x41a21f) and PS Vita (host writes the
  claw in guest memory each frame); top speed or Unlocked, 5 bindable mouse buttons, with the pad. NOTES.md "TxK
  spinner / mouse". Scripted checks pass; owner to try by hand; play folder refreshed (txk.exe + txkpc helper, .2026-12-12.bak).
- 2026-12-12 (last): defaults - mouse top speed Unlocked (TxK PC / Vita, T4K), T3K gameplay + level-end travel 20
  ticks/s (owner's own t3k_settings.txt still has 22: theirs to change); TEMPEST 2500 launcher art (neon cover + logo,
  tools/t2500_art.py), title "TEMPEST 2500, OR SPACE HORSE". Play folder refreshed with all of it (.2026-12-12b.bak;
  art\t2500*.png new).
- Session-by-session history up to 2026-12-09: NOTES.md "Session history".
