# Tempest 2000: PC OpenXR prototype

The optional `--vr` mode presents Tempest 2000 through the active OpenXR runtime on Windows. It uses D3D11 and
does not depend on a particular headset vendor. The ordinary desktop launch remains the default.

## Run

1. Select your headset software's OpenXR runtime and connect the headset.
2. Run from PowerShell, providing your own Jaguar cartridge image:

   ```powershell
   .\tools\run_t2k_vr.ps1 -Rom 'C:\Games\Tempest 2000.jag'
   ```

3. Use OpenXR controllers, a physical gamepad or keyboard. XR controllers feed the existing gamepad bindings;
   the default mappings are below. F9 recenters position and horizontal facing. Escape or gamepad Back opens
   settings. Close the mirror window to quit.

The helper uses `build\userdata\vr` for settings/saves and captures diagnostics in `vr-stderr.log` there. Pass
`-UserData` to choose another folder. It does not use the desktop game's default saves. The executable also accepts
the ROM, `--vr`, and `--userdata=<folder>` directly.

For a headset-free side-by-side preview, add `-Preview`. This exercises both eye renders with a simulated 64 mm
eye separation. It does not load an OpenXR instance or connect to a headset. Actual VR uses the runtime's eye poses,
eye separation, asymmetric fields of view and recommended render sizes. The mirror displays both eyes.

`-Distance 1.5` sets the scene's forward offset in metres. `-Scale 0.02` sets metres per original game unit. Both are
also available as `--vr-distance=1.5` and `--vr-scale=0.02` on the executable. These defaults are provisional and need
headset evaluation.

## OpenXR controllers

The runtime receives suggested bindings for the core Touch, Index, Vive wand, Windows MR and simple-controller
profiles. It may provide its own remapping. The following are defaults; T2000's existing Controls settings also
apply to XR input. The private SDL pad is merged with the selected physical pad, so selecting a controller by
name does not disable XR controls. No driver installation is needed.

| Action | Touch | Index | Vive wand | Windows MR |
| --- | --- | --- | --- | --- |
| Move / menu navigation | Left stick | Left stick | Left trackpad | Left stick |
| Fire / confirm (A) | Right A | Right A | Right trackpad click | Right stick click |
| Jump (X / LT / RT) | Left X or either trigger | Left A or either trigger | Left trackpad click or either trigger | Left stick click or either trigger |
| Superzapper / cancel (B) | Right B | Right B | Right grip | Right trackpad click |
| Superzapper (RB) | Right grip | Right squeeze | Unbound | Right grip |
| Option (Y) | Left Y | Left B | Left grip | Left trackpad click |
| Camera (LB) | Left grip | Left squeeze | Unbound | Left grip |
| Pause (Start) | Left menu or right stick click | Right stick click | Right menu | Right menu |
| Settings / close settings (Back) | Left stick click | Left stick click | Left menu | Left menu |

1. Left-stick/trackpad input has an 18% deadzone and retains full travel. XR Y is converted to SDL's downward-positive
   convention. The game's stick mode and movement tuning remain in use. The right stick is exposed as a native
   gamepad axis, although T2000 uses the left stick for movement.
2. Bindings keep Fire and Jump on distinct controls. Simple controllers provide right Select as Fire/confirm,
   left Select as Jump, right Menu as Pause and left Menu as Settings. They cannot provide analog movement or
   every game function without runtime remapping. Stick clicks on Touch/Index provide Back/Start rather than L3/R3.
3. XR input is sampled once per frame before SDL/game input. Losing OpenXR focus, valid tracking or a controller
   publishes neutral state, releasing buttons and triggers. Desktop-window focus is independent of headset focus.
   Keyboard and physical-gamepad input remain available; the stronger stick axis wins when both pads are used.
4. Action setup, active profiles and controller activation use `[T2K-VR-INPUT]` in `vr-stderr.log`.

The action paths use the [Khronos core interaction profiles](https://registry.khronos.org/OpenXR/specs/1.0/html/xrspec.html#semantic-paths-input-profiles).

## Build

Use a Visual Studio x64 developer shell with Clang, Ninja and CMake. Supply SDL 3.4.16 sources and an OpenXR SDK
installation, or an extracted official Khronos `OpenXR.Loader` NuGet package (tested with 1.1.65):

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ `
  -DTEMPEST_SDL_SOURCE_DIR='C:/deps/SDL3-3.4.16' `
  -DTEMPEST_OPENXR=ON -DTEMPEST_OPENXR_ROOT='C:/deps/OpenXR.Loader.1.1.65'
cmake --build build --target t2k t2k_stereo_test t2k_vr_input_test
ctest --test-dir build -R '^t2k_(stereo|vr_input)$' --output-on-failure
```

The build copies `openxr_loader.dll` next to `t2k.exe`. The default `TEMPEST_OPENXR=OFF` build needs no OpenXR SDK
or loader and still supports `--vr-preview`. Dependency paths are local CMake cache settings, not repository content.

Sources: [SDL 3.4.16](https://github.com/libsdl-org/SDL/releases/tag/release-3.4.16),
[Khronos OpenXR loader](https://github.com/KhronosGroup/OpenXR-SDK/releases/tag/release-1.1.65).

## Rendering and current limits

1. Simulation, gamepad bindings, audio and run-ahead stay in the normal T2K loop. OpenXR actions publish an SDL
   gamepad consumed by gameplay, button remapping and settings menus. A captured/interpolated scene is
   drawn for both eyes; rendering the second eye does not run the emulator again. OpenXR's `xrWaitFrame` paces VR,
   and simulation pauses while the session lacks focus or valid tracking. The desktop mirror does not impose vsync.
2. The remaster retains camera depth alongside its projected primitives. Stereo rendering reconstructs the captured
   camera-space geometry, applies the relative headset pose and projects through each eye's own FOV. Web surfaces,
   vectors, solid enemies, starfields, particles, sprites and tunnel-bonus points retain their available depth.
   Geometry outside the desktop crop is retained, but anything already omitted by the original game is unavailable.
   The original painter ordering is retained; the prototype does not add a 3D depth buffer.
3. Bitmap artwork and the HUD remain on a tracked plane. Original flat shapes remain flat within the scene.
   Some bonus backgrounds, screen-space ripples, Mode 7 effects and framebuffer melts use a tracked flat picture.
   Feedback is not advanced separately for each eye. Stereo feedback, full scene coverage and the original glow
   treatment need further work; this is not a finished VR conversion.
4. The initial presenter requires the SDL D3D11 renderer and OpenXR runtime to use the same GPU. It checks the runtime's
   adapter LUID and minimum feature level and reports a mismatch instead of creating an incompatible session. Eye
   images are copied on the GPU into sRGB OpenXR swapchains; there is no per-eye CPU framebuffer readback.
5. Headset comfort, scale, apparent depth, visual effects, runtime interoperability and performance require live
   headset testing. The local stereo preview and projection tests do not validate those results.

Tempest 3000, TxK and the other games are not changed by this prototype.

## Local validation (2026-12-01)

1. Windows Release builds passed with `TEMPEST_OPENXR=ON` and `OFF`. The OFF executable had no OpenXR loader import.
2. The stereo test passed for disparity direction/depth, asymmetric FOV, head rotation/translation, recentering and
   frustum clipping. Game and settings-menu previews rendered successfully without creating an OpenXR instance.
3. A scripted 2,300-frame desktop run matched the v1.3.3 executable exactly for RAM hashes, the original screenshot
   and the remaster screenshot. All scripted runs used separate folders under `logs\vr-check`.
4. The VR input test exercises the actual SDL virtual gamepad and existing controls: neutral triggers, stick
   range/Y direction, Fire/Jump/Zap/Pause/Settings, remapping, physical-pad event separation and full release on
   focus loss. Hardware controller bindings still require live headset validation on each supported profile.
5. A short launch through the active SteamVR/OpenXR runtime initialized and attached the controller actions and
   SDL pad successfully. It reached synchronized session state; the smoke-test instance was then closed. It used
   isolated test saves under `logs/vr-check/`. This validates initialization, rather than physical controller use.
