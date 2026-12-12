# Reconstruction checkpoint 1

Historical first experiment. Current coverage and limits are maintained in [NATIVE-COVERAGE.md](NATIVE-COVERAGE.md).

## Established

- User ROM: 2,097,152 bytes, MD5 602bc9953d3737b1ba52b2a0d9932f7c; byte-for-byte equal to mwenge/tempest2k/orig/t2k.jag.
- RMAC built locally with MinGW. The annotated CPU source and nine GPU modules assemble; auxiliary assembly units also generate objects/listings.
- Rebuilt yak listing yields 3,104 symbols, including data/constants and internal labels. The layout uses text $802000, data $4000 and BSS $EFA8 from the original linker metadata.
- The original ROM’s 41 update, 18 vector-draw and 27 solid-draw table pointers all match the corresponding rebuilt symbols. At this initial experiment the complete cartridge had not yet been relinked. It now matches every ROM byte; see evidence/rom-rebuild.json.
- Native claw velocity logic passes 19,712 original 68000 routine executions. The capture runner repeats successfully. No hardware performance claims are derived from the fixture.

## Architecture visible in source

Frame is the VBlank/timer interrupt path. It builds and updates the Jaguar Object Processor display list, handles double-buffer handoff and updates game state. The foreground mainloop responds to sync, builds the drawing screen and invokes the current drawing routine. These clocks and ownership boundaries need explicit reconstruction rather than a single generic frame loop.

Object motion dispatch is run_vex, indexed by the signed word at object offset 54; draw_vex is indexed at offset 34. Objects carry previous/next links at 56/60, deletion state at 50 and enemy state at 52. The source describes 64-byte object records. The callback table inventory marks every full callback as not reconstructed, including player callbacks that use the validated internal claw helper.

The GPU is loaded with several named overlays. The CPU-side yakgpu.s loader/dispatch layer, the overlay routines, the blitter operations and the Object Processor are separate responsibilities. Audio and the DSP path also need their own audit; availability of the main assembly does not mean the entire audio implementation is already native.

## First translation

src/claw_velocity.h preserves original 32-bit modular arithmetic and signed comparisons. Direction reversal first stops the claw for a tick. Acceleration that would overshoot the speed bound leaves the old velocity unchanged. Rotary movement consumes the selected accumulated displacement and clears acceleration, with player-two reversal when conswap is active. Demo mode retains pad behavior. These distinctions are checked against original execution, including extreme arithmetic values as well as ordinary game inputs.

The fixture stops at entry to domove. It does not test full register/CCR preservation, lane-position update, lane-colour writes, XY/camera placement or rendering. Those are still work, not stubbed-out completed features.

## Next work

1. Finish domove and the player-shot/jump callbacks using before/after state comparisons; keep original precision and cadence initially.
2. Reconstruct object allocation, list traversal, deletion and callback dispatch, followed by every run_vex entry and its collision/lifetime dependencies.
3. Establish deterministic scripted scene snapshots for boot, menus, normal play, powerups, death, level travel, all bonus types and two-player/other game variants.
4. Reconstruct all retail rendering paths directly from the verified ROM, including GPU overlays, blitter/OP semantics and audio. The collection renderer is out of scope.
5. Require coverage and continuation evidence before describing the full game as playable or complete. Enhancement work follows a faithful baseline.

Baseline snapshots expose sampled PCs and mainloop drawing pointer, not instruction tracing, all-call coverage, CPU/GPU timings or measured hardware pacing. Neutral input is supplied by an input callback so background keyboard use does not control the reference game. No speed-up patches or interpolation are applied.

## Desktop behavior

Window mode is 1 in this build. Mode 2 was fullscreen and changed desktop resolution during early setup; it has been removed from all reference profiles and the runner. A subsequent reference run preserved the observed 2048x1152 desktop before and after while all 19,712 comparisons still passed.

This initial experiment does not define the full work order. The comprehensive inventory and strategy in STRATEGY.md supersede its short next-work sketch.
