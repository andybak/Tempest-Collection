# Tempest 2000 native reconstruction research

A function-by-function native C++ reconstruction, validated against the original game in BigPEmu. The playable desktop build boots from the original Jaguar cartridge image and runs the native game in a normal window.

The native code cold-boots from a retail cartridge image and implements the foreground scenes, interrupt-driven gameplay, graphics and audio. Controlled cartridge runs cover title and credits, mode and web selection, Traditional, Plus with a human or AI partner, Tempest 2000, Duel, bonus wins and losses, death, initials, rematches and the final unlock. Some comparisons deliberately set up rare outcomes. See [reference fixtures](docs/REFERENCE-FIXTURES.md) for the interventions.

During a separate NTSC free-running combat comparison, 128 consecutive displayed pictures, 2,781 GPU submissions and 469 interrupt entries matched from a single initial state. A further 128 PAL pictures match. Both comparisons use the original interrupt order. The native title also matches 64 consecutive pictures in each video region using the original foreground completion times. The PAL opening also predicts all 64 pictures from its initial entry using measured transfer costs. The desktop runtime schedules work independently. During a separate cold-boot combat exercise it published 1,108 pictures across 2,212 NTSC refreshes and 1,511 across 3,021 PAL refreshes. BigPEmu published one picture every two refreshes in the measured combat passages. Exact interrupt placement can differ elsewhere.

All 41 object-update table entries, all twelve active wave factories, all nine linked GPU programs, the Object Processor paths used for game scanout, and all seven soundtrack sequences have original-execution comparisons. We compare native pixels in Jaguar colour storage and native stereo samples before host conversion. [Detailed coverage](docs/NATIVE-COVERAGE.md) and [validation results](docs/evidence/native-validation.json).

The reference assembly comes from [mwenge/tempest2k](https://github.com/mwenge/tempest2k). The original assembly and assets stay under ignored local/; this workspace contains the native reconstruction, capture tools and coverage inventory.

The complete rebuilt cartridge matches every supplied ROM byte. The inventory includes 22 reviewed callback tables with 171 entries, 44 indirect transfers and 506 candidate semantic entry regions. These are scope records, not a completed-function count. Nine loaded GPU programs are present, with 37 selector branches; an additional ians.gas source is not linked as an independent retail overlay.

See docs/STRATEGY.md for the complete reconstruction strategy and docs/RECONSTRUCTION.md for the first experiment’s validation boundaries. See docs/inventory/dispatch-domains.json for callback domains and docs/native-contracts.json for local native contracts.

## Play on desktop

Build with CMake and a full SDL3 development package. Point SDL3_DIR at the directory containing SDL3Config.cmake if it is outside CMake's search path.

```powershell
cmake -S . -B build -DT2K_DESKTOP=ON
cmake --build build --config Release --target tempest2000
./build/Release/tempest2000.exe 'path/to/Tempest 2000 (1994).jag'
```

Append `--pal` for PAL timing and video. Arrow keys move, Z/X/C press Jaguar A/B/C, Enter pauses and Tab presses Option. The number row and square brackets provide the Jaguar keypad and its star and hash keys. Escape closes the window. Two gamepads are supported. Use the D-pad and the west, south and east face buttons. The original rotary option enables horizontal mouse movement on port one. Cartridge settings and scores persist in the application's user data directory.

## Tempest Collection on PC

The collection frontend builds as a separate `t2k.exe` target. See [launch, bindings and integration instructions](app/collection/README.md).

## Reproduce the reference setup

The supplied BigPEmu developer build is copied to ignored local/BigPEmu for isolation. Never replace the user’s original installation. Supply your own ROM and obtain BigPEmu separately. No emulator, ROM, BIOS or original assets belong in a published package.

Clone the two reference repositories under local/ (the exact revisions used are in docs/checkpoint.json):

```powershell
git clone https://github.com/mwenge/tempest2k.git local/tempest2k
git clone https://github.com/mwenge/rmac.git local/rmac
python tools/build_rmac.py --gcc C:/msys64/mingw64/bin/gcc.exe
python tools/assemble_reference.py
python tools/inspect_reference.py --rom 'path/to/Tempest 2000 (1994).jag'
```

The assembly step generates objects and listings. Then `python tools/verify_rebuild.py --rom "path/to/Tempest 2000 (1994).jag"` resolves their relocations and checks every rebuilt cartridge byte against the supplied ROM. This now matches the complete 2 MiB image. Comments and prior implementations are not specifications.

Copy the full pre-existing BigPEmu development distribution (including its ReadMe files) into local/BigPEmu, then run the isolated CPU fixture:

```powershell
python tools/run_reference.py --rom 'path/to/Tempest 2000 (1994).jag' --mode claw
cmake -S . -B build "-DT2K_REFERENCE_CAPTURE=local/captures/t2k_claw_vectors.bin"
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

The claw fixture temporarily replaces guest machine state inside its own isolated emulator process to execute test vectors. It must not be used during actual gameplay. The original cartridge instruction bytes remain untouched, and the entry signature plus ROM identity are checked. The runner terminates only the process it created after the capture completes.

The baseline mode captures 6,000 boot/attract frame snapshots with neutral controller input and no gameplay/rendering patches:

```powershell
python tools/run_reference.py --rom 'path/to/Tempest 2000 (1994).jag' --mode baseline
```

The reference launcher uses Window mode (1280x720 window) so it does not change desktop resolution. Run-ahead is disabled. Script modules are explicitly selected by bare module name. The scripts and output stay in the isolated copy; original settings and saves are not used. Emulation is the validation reference, not the intended shipping runtime.

## Credits

Original game: Llamasoft. Annotated assembly: mwenge/tempest2k and its documented original-source provenance. Reference emulator: BigPEmu and its developer tooling. The Tempest Collection renderer and its game-specific patches are not implementation dependencies or semantic references for this project. No new blanket license is assigned to original/reference material.

The agreed scope and reference policy are recorded in AGENTS.md. No enhancements are planned before faithful reconstruction is complete.

## Deep inventory tools

```powershell
python -m pip install --target local/python-deps -r requirements-analysis.txt
python tools/verify_rebuild.py --rom 'path/to/Tempest 2000 (1994).jag'
python tools/inventory_program.py --rom 'path/to/Tempest 2000 (1994).jag'
python tools/inventory_dispatch.py --rom 'path/to/Tempest 2000 (1994).jag'
```

The decoder is an analysis aid, not a behavioral specification. `docs/inventory/summary.json` states the limitations. Reviewed indirect-origin hints and work-package contracts are maintained separately from generated call records.

## State and GPU comparisons

```powershell
python tools/make_state_cases.py --rom 'path/to/Tempest 2000 (1994).jag'
python tools/run_reference.py --rom 'path/to/Tempest 2000 (1994).jag' --mode state
python tools/run_reference.py --rom 'path/to/Tempest 2000 (1994).jag' --mode gpu-clear
cmake -S . -B build "-DT2K_STATE_CAPTURE=local/captures/t2k_state_vectors.bin" "-DT2K_GPU_CLEAR_CAPTURE=local/captures/t2k_gpu_clear.bin" "-DT2K_RETAIL_ROM=path/to/Tempest 2000 (1994).jag" "-DT2K_REFERENCE_CAPTURE=local/captures/t2k_claw_vectors.bin"
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
python tools/record_native_validation.py --rom 'path/to/Tempest 2000 (1994).jag'
```

The state fixture has about 2.07 GB of inputs and 4.24 GB of captured output. These remain ignored under local/. They intentionally mask CPU interrupts, halt GPU/DSP and install an Object Processor STOP list during isolated CPU checks. The GPU-clear fixture instead launches the original GPU operation through the retail gpurun/gpuwait loader, with unrelated display/audio work halted. The CPU fixture also captures driver state and shared DSP command memory through supported 32-bit bus accesses. Neither fixture is an ordinary game session or a performance benchmark.

## Geometry and vector comparisons

```powershell
python tools/make_geometry_cases.py --rom 'path/to/Tempest 2000 (1994).jag'
python tools/run_reference.py --rom 'path/to/Tempest 2000 (1994).jag' --mode geometry
python tools/run_reference.py --rom 'path/to/Tempest 2000 (1994).jag' --mode gpu-transform
python tools/run_reference.py --rom 'path/to/Tempest 2000 (1994).jag' --mode gpu-vector
python tools/run_reference.py --rom 'path/to/Tempest 2000 (1994).jag' --mode gpu-view
python tools/run_reference.py --rom 'path/to/Tempest 2000 (1994).jag' --mode gpu-web
cmake -S . -B build "-DT2K_GEOMETRY_CAPTURE=local/captures/t2k_geometry_vectors.bin" "-DT2K_GPU_TRANSFORM_CAPTURE=local/captures/t2k_gpu_transform.bin" "-DT2K_GPU_VECTOR_CAPTURE=local/captures/t2k_gpu_vector.bin" "-DT2K_GPU_VIEW_CAPTURE=local/captures/t2k_gpu_view.bin" "-DT2K_GPU_WEB_CAPTURE=local/captures/t2k_gpu_web.bin" "-DT2K_RETAIL_ROM=path/to/Tempest 2000 (1994).jag"
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
python tools/summarize_renderer_captures.py
python tools/record_native_validation.py --rom 'path/to/Tempest 2000 (1994).jag'
```

All captures and original assets stay under ignored `local/`. The capture runner always uses a window and preserves desktop resolution. CPU preparation tests end explicitly at submission; full-pixel tests execute the actual GPU/blitter and compare completed storage. Timing comparisons specify where they use original interrupt boundaries.

The native foreground now follows title reset into active gameplay, or through the high-score table and credits into the self-playing demo. The corresponding cartridge comparisons cover 1,280 and 2,688 consecutive video updates respectively. See [native coverage](docs/NATIVE-COVERAGE.md) for the comparison boundaries and remaining work.

The bonus courses, duel rematch and final result, campaign unlock, Game Over, initials and cartridge-save reset have continuous cartridge comparisons. See [native coverage](docs/NATIVE-COVERAGE.md) for their starting conditions and validation boundaries.
