# Tempest 2000 native integration for Tempest Collection

## Task for Claude

Integrate Frogacuda's native Tempest 2000 runtime into jedeyesniv-art/Tempest-Collection on Windows x64. Start with the existing Tempest 2000 launcher entry. Trace its executable name, arguments, package staging, SDL version and userdata location in the target checkout. Preserve that entry and its return-to-launcher behavior. The binary archive can be tried in a copy of an installation before merging source.

## Launch and data contract

Place t2k.exe beside TempestCollection.exe. Launch it as a child with `t2k.exe --from-launcher`; wait for exit and restore the launcher. Paths default to directories beside the executable, independent of the working directory. The game searches game/ and then the executable directory for the supported 2 MiB retail Jaguar cartridge, recognized by contents. For isolated testing use `t2k.exe "path/to/cartridge.jag" "--userdata=path/to/test-data"`. A missing or mismatched ROM shows an error and exits with status 1.

Preserve userdata/ on installation and upgrade. settings.txt carries overlay preferences and existing bindings. tempest2000-native.eeprom stores native cartridge progress. Use the included volume integration for the t2k game key. Keep existing emulator saves available for rollback. A ROM must be supplied separately.

## Build and staging

Use CMake, a Windows x64 C++20 toolchain, and SDL3 development files. The packaged binary uses SDL 3.4.16. From the extracted source root run:

```powershell
cmake -S . -B build -A x64 -DT2K_COLLECTION=ON "-DSDL3_DIR=C:/path/to/SDL3/cmake"
cmake --build build --config Release --target t2k
```

Point SDL3_DIR at the directory containing SDL3Config.cmake. Stage Release/t2k.exe and the matching SDL3.dll from the build output. When the collection ships one SDL DLL for multiple titles, compare versions first. Build against the collection's chosen compatible SDL3 and smoke-test its other clients before changing the shared DLL. Keep its license with the binary distribution.

src/ owns the reconstructed game, timing, audio mixer and rendering. app/collection/main.cpp owns ROM discovery and process startup. collection_window.h connects the host clock, input, presentation and sound settings. collection_menu.cpp defines overlay choices. app/collection/shared/ contains the Collection UI and settings implementation adapted from jedeyesniv-art. Compare it with the receiving revision before sharing code across titles. Keep the native presentation path and avoid adding a second game loop, renderer or input mapper in the launcher.

Gate courses (including the psychedelic variant) accept proportional horizontal and vertical left-stick movement. The tunnel uses horizontal stick travel to rotate. Spinner or mouse travel steers horizontally in both, using the existing spinner sensitivity and reversal settings. The D-pad and keyboard still use the cartridge controls.

## Settings contract

| Overlay option | Key | Values | Default |
|---|---|---|---|
| Graphics | t2k_enhanced | 0 Original, 1 Enhanced, 2 Remaster (collection) | Remaster |
| Frame cap | t2k_frame_cap | 0 Native refresh, 30, 60, 120 | Native refresh |
| 3D sound | t2k_spatial_audio | 0 Off, 1 On | On |
| Two-effect limit | t2k_two_effects | 0 up to sixteen effects, 1 up to two | Off |

The cap is bounded by the monitor refresh and applies independently of the graphics mode. The sound limit affects simultaneous sound effects only. Enhanced settings for models, webs, particles and feedback persist across graphics-mode changes.

## Acceptance checks in the receiving checkout

1. Launch from the collection with an existing game folder, open the overlay, return to the launcher, and launch again. Confirm existing keyboard and controller bindings survive.
2. Switch Original and Enhanced in a running game. Check title feedback, transitions, gameplay, and a return to title. Original should show the cartridge picture in 4:3. Enhanced should restore the chosen effects and widescreen framing.
3. Test each cap on a high-refresh monitor. Check presentation frequency independently of game speed and verify Native refresh after moving the window to another monitor.
4. In Duel at 4:3 and ultrawide, verify the two web centers at one quarter and three quarters of the visible width. Check both players' shots. Inspect the green Spiker at several depths for visible separation between turns.
5. Exercise both audio switches independently during sustained fire and explosions. Check left/right placement and distance with spatial sound enabled, the two-voice ceiling when selected, and continued music playback.
6. Relaunch to verify settings and progress. Smoke-test other Collection titles if the launcher or shared SDL runtime changed. Keep the previous executable and DLL together for rollback.

## Remaster presentation

Select **Picture → Graphics → Remaster**. Fine-tune Remaster controls beam width, particles, spawn markers, lightning, enemy shots and power-ups. Enhanced and Remaster share the native Direct3D 11 renderer. CRT+ and CRT++ use the collection shaders from jedeyesniv-art. Remaster defaults to CRT++ with light-layer trails. Original has an independent CRT selection that defaults to Off. The CRT tuning sliders are shared. Enhanced defaults to its unfiltered presentation. With Graphics set to Enhanced, choose CRT → CRT look → CRT++ to enable separate raster and light processing. The native beam and photon layers bypass the raster mask and scanlines. The score artwork and dancing text retain their raster treatment and excite the trails.
