# Native reconstruction coverage
 
The native cartridge now covers every declared foreground scene. Controlled comparisons run through all four game modes, both types of bonus course, ending, rematch and initials. Separate NTSC and PAL combat replays each match 128 consecutive pictures and GPU command parameters. The independent video, input and sound clocks have regional measurements. The independent PAL opening predicts its first 64 pictures from the starting refresh and native transfer sizes. The combat replays supply interrupt boundaries. A standalone host and independent whole-game timing remain open. The sections below record individual contracts and their validation boundaries.


This checkpoint establishes local C++ contracts against unmodified retail instruction bytes. It is not a playable build, a whole-game accuracy claim, or a completed-function percentage. `native-contracts.json` maps the original entry names/addresses to native files. `evidence/native-validation.json` records successful comparator output and hashes of captures, executables and source.

## State and lifecycle

The native memory layer preserves big-endian bytes, 24-bit bus addressing and original word/long alignment. It distinguishes cartridge, main RAM and DSP shared RAM, and rejects unimplemented device registers. DSP storage is a data model for native sound commands; it is not an instruction interpreter. Integer helpers explicitly retain modular widths, signed branch semantics and condition codes rather than relying on signed C++ overflow.

The state matrix has 132,692 original executions. All documented main/DSP RAM regions and return CCR bits are compared, along with declared numerical results and callback order. Native writes outside the captured regions fail validation.

| Contract group | Scope established |
| --- | --- |
| Object/priority pools | Initialization, list transfers including same-list moves, insertion, front/back removal, counter boundaries and signed terminators |
| Table RNG | Original table, word pointer wrap, byte and scaled outputs, exact consumption and flags |
| Update traversal (`rob`) | Signed update dispatch, saved-next order, genuine callbacks, negative deletion marker ends traversal |
| Draw traversal (`d_obj`) | Three deletion classes, player ownership counters, head/middle/tail unlink, list lock writes, saved-next order; live draws use only genuine state-only `rrts` and `changex` callbacks in these fixtures |
| Basic update entries | `rrts`, `player_shot`, `run_zap`, `kill_shot`, `blowaway`, `oblow`, `go_downc`, `go_downf`, `run_pixex`, `run_prex`, `xshot`, `xr_pixex`, `oblow2`, `run_fw`, `run_mirr` |
| Bullet collisions | `collie`, `xzcollie`, `mcollie`, `colok`, `zappit`, `dxle`, `kbull`; shot/ring/spike/super-spike, solid/vector, head-to-head and zap gates |
| Player collision | `checlane`, `checlane_only`; vulnerability, both players, jump/depth threshold, head-to-head and word-overflow cases |
| Full player callbacks | `claw_con1`, `claw_con2`, `sclawr`, `frab`: firing gates/delay, slot search, ownership-specific shot textures, laser mode, jump integration/landing/camera, demo input and original pad/rotary control |
| Full enemy callbacks | `run_flipper` (three motion states/six behavior selectors), `run_pulsar`, `run_pspark`, `run_ashot`, plus head-to-head generator; includes captures, head-to-head wins and conversion between enemy families |
| Score/lives | Decimal carry, beast-mode repetition, all 14 score-table entries, extra-life boundaries, life counter wrapping, sound requests and extra-life object creation |
| Death/messages | Deferred death setup and real draw-pass `changex`, vector/ring/pixel/power-up branches, player-hit reset/scream, message creation and expiry |
| Sound effect publication | Native `PLAYFX2` and `fox`: priority defaults, signed allocation/replacement, freed voices, six/two-channel modes, volume/pitch parameters, returned handles and original DSP publication order |
| Enemy generation | Enemy-shot delay/gates and creation; base, probabilistic and explicit super/beast flipper factories; full flipper target selection including vulnerable-player choice/RNG ties; head-to-head generator start/move/spawn and shot response |
| Camera | One/two-player preset targets, fractional target preservation, movement during jumps, head-to-head distance, original BPL behavior and roll correction |
| Lane pursuit | `lor` original left/right choice, connected/open webs and demo same-lane return |
| Web geometry | Current/left/right/explicit lane queries, connection wrapping, original endpoint scaling and midpoint rounding, placement and orientation |
| Player movement | Complete `clawcon` through `domove` and `nutargg`: velocity, rotary consumption, open/closed boundaries, fractional position, lane colours, XY, panning fields and polygon/flip selection |

The 21,312 continuous fixture steps retain both predecessor RAM and CCR. Chains initialize a pool, allocate several objects, run their real callbacks, reclaim them in the draw pass and allocate again. Separate chains repeatedly insert/remove priorities. The native checker must match the next original preimage without restoring state. Additional chains run `run_h2hgen` through `rob`: starting a lane crossing, completing its 16 motion steps and spawning the pair. The saved-next pointer prevents the newly prepended flippers from receiving updates in that same traversal. The later `run_flipper` behavior is now also reconstructed and covered by its own mode matrix. Additional chains cover 120-step jumps with declared pad changes, repeated score awards across extra-life boundaries, hit/score/sound/deferred draw conversion/effect expiry/reclamation, and complete message expiry. These are controlled call chains, not original whole-game scheduler execution. Foreground rendering and DSP consumption are intentionally stopped in this fixture; skipping their calls in a fixture does not supply runtime substitutes.

The independent 19,712-case velocity-only fixture remains as a regression check. Its earlier limitation at `domove` is now complemented by the composed movement contract; the current matrix additionally validates the complete `claw_con1`/`claw_con2` callbacks, including firing, jumps, demo decisions and their sound/allocation dependencies. Player-claw initialization, resurrection, two-player explosion/waiting behavior and droid initialization are now also locally validated. This still does not establish the complete death scene, boot/session initialization or whole-game flow.

## Native vector operations

`clear_vector_framebuffer` reconstructs the completed storage effect of retail llama selector 0 (`undraw`). It clears 384 pixels across 240 NTSC rows or 280 PAL rows in original 16-bit storage. Thirty-two original executions match byte-for-byte, including different aligned screen bases, initial contents and guard rows.

The vector kernels now also reconstruct llama `vect3d`, goat `view_otm`, and goat `vect3d`. Their completed stored outputs are compared independently from CPU preparation and asynchronous scheduling. Fast-vector fixtures compare all 384x280 CRY16 words, all 44 cache slots and six sine/cosine values. Matrix-vector fixtures compare all framebuffer words and both 3x3 matrices. Original GPU and blitter execution supplies the expected bytes; no collection renderer is involved.

The full pixel fixtures explicitly wait for the final blitter job as well as the GPU. The retail `gpuwait` itself only waits for the GPU. This extra fixture wait defines a completed-storage comparison boundary and is not inserted into the reconstructed game's scheduler. Device overlap and completion order remain open runtime obligations.

## Reference isolation and limitations

CPU fixtures deliberately mask interrupts, stop GPU/DSP and redirect the Object Processor to a genuine STOP list. During expansion of the captured RAM region, a display-list writeback initially appeared as a collision mismatch. The original collision path did not write that address; the unrelated Object Processor was still updating the boot display. Stopping its display list removed that interference without masking any compared byte or changing cartridge code.

GPU-clear fixtures halt unrelated display/audio work, then execute the original loader and GPU program normally. All reference runs use window mode 1 and preserve desktop resolution. Captures and original assets remain ignored under `local/`.

Unresolved native callbacks throw. The traversal test adapter's GPU wait is empty only for genuine state-only `rrts`/`changex` callbacks that submit no GPU work, with the GPU halted. It is not a runtime renderer. Native vector pixel kernels and their CPU preparation boundaries are now present, but full callback/device orchestration remains unresolved. Polygon, particle, texture and text families remain unfinished.

RAM output checks do not observe every original bus transaction, all interrupt interleavings or every caller-live register. Word-level geometry results and declared collision pointer/results are checked; remaining register liveness must be reviewed as native callers are composed. Synthetic matrices do not prove all reachable real-game states. No input, cadence, precision, visuals or gameplay upgrades have been introduced.

## Remaining reconstruction

All 41 original `run_vex` entries now have native dispatch routes with local original-execution comparisons. The larger `run_objects` loop is separately reconstructed and validated; it is not replaced by `rob`. All twelve active wave-factory selectors are connected. These are local and controlled composed contracts: scene drivers, original level initialization/difficulty, frame scheduling and whole-game execution still require reconstruction and validation.

Rendering still needs complete CPU draw/callback orchestration, layered vector effects, polygon/particle/texture/text families, the other retail GPU operations, remaining blitter uses, display CRY conversion and Object Processor behavior. The fast and matrix vector pixel kernels are now locally validated. Audio still needs driver initialization, tracker processing, DSP command consumption/mixing and output; CPU-side effect allocation is now native. Boot, menus, bonus modes, transitions, persistence, original timing and reset-to-game validation remain open. None are supplied by emulator fallback.

## Camera and generation checkpoint

The camera implementation retains high-word writes to targets without clearing their existing fractions. Camera stepping uses the actual negative flag from the original subtraction where the ROM uses BPL; it does not substitute an overflow-corrected signed comparison or clamp overshoots. Two-player midpoint arithmetic keeps the original word wrapping and two stages of halving.

The flipper factory originally failed a comparison because its outer `make_flipper` entry was mistaken for the shared `maflip` body. The original outer entry can consume an extra random byte and select `make_sflip2`. Both the selection and all explicit super/beast factory variants are now reconstructed and tested, including probability/word-overflow boundaries and failed allocation. The mismatch was fixed in native behavior; no output byte was excluded from comparison.

The head-to-head generator callback has all three dispatch states connected to native geometry, lists, flipper creation and collision handling. Generated flippers' gameplay updates, scoring and player-hit events are now also reconstructed; full scheduler, rendering and mode/session integration remain open. There is no claim that head-to-head mode is playable.

## Scoring, deaths and complete callback checkpoint

The first CPU sound-driver contract was reconstructed from the ROM-matching encoded 68000 driver, using decoded instructions rather than its eight-character symbol names as a specification. Its allocator scans priorities with signed comparisons, chooses the last eligible equal-priority voice, refreshes stopped voices, publishes parameters behind a stopped marker, then publishes command 28. `fox` preserves its original parameter reset and handle behavior. The DSP is halted in these fixtures, so this proves CPU publication and storage, not mixing or audible correctness.

The player-hit comparison exposed a missed continuation after `clzapa`: weapon/jump resets, default shot speed, claw display changes and scream handling. These are now included. Player-shot comparison also corrected texture selection: the source rectangle/dimensions depend on player ownership, while laser mode separately changes the draw callback and sound. Both changes were fixed in native behavior; no mismatching state was masked.

Pulsar splitting retains the original double write to the parent's direction and the untouched child's direction field. Full flipper tests include all motion/behavior selectors, Superzapper kills, reflected bullets, one/two-player capture and head-to-head scoring/winner state. Full player tests include jump landing and immediate repeated jump when held, as expressed by the retail control logic. No control or gameplay redesign is included.

The capture runner now checks for a complete, correctly sized output before reporting an exited emulator. One expanded capture finished and closed its file before the process-exit poll; the complete artifact and all original comparisons were retained. Partial output still fails validation.

## Enemy, wave and world-loop checkpoint

Native tankers preserve all three release paths and their child order. Fuseballs retain their climb/cross/retreat modes; spikers retain spike selection, construction, build duration and retreat; spike collision retains temporary depth restoration, Superzapper exclusions and superspike behavior. Mirrors retain durability and bullet takeover into both reflected-shot callbacks. Enemy droids retain all four modes. Constructors preserve untouched fractions/fields, counters and RNG consumption rather than normalizing them.

Player resurrection, friendly droid movement/firing, duel claw/shield/shot behavior and duel balls/generators are native. `mkdroid` retains the retail double decrement of `ofree`. `czoom2` retains its word-sized pitch shift inside a long value. The native warp sound modulation and sound flushing publish original CPU commands; they are not an audio mixer.

`init_wave` and `run_wave` are checked as actual public entries as well as `setnewgen`/`newgen`. Their retail entry branches bypass the older ASCII interpreter bodies. This establishes the active entry routing, not a blanket claim that every interior legacy label is unreachable. The active generator preserves the half-period initial timers, sentinel placement, original raw-negative budget branch, classic-mode selector suppression, and duration consumption after permitted but failed factory attempts.

`run_objects` retains pulsar phase/timing, distant pixel arrivals, phase-gated pulsar admission, saved-next traversal, original nearest/furthest enemy tracking, lock behavior, diagnostic writes, Superzapper cleanup and departure setup. It uses the native callback table. Twelve connected profiles each run 240 wave/world updates, with every intermediate captured state compared. Separate sequences cover tanker children, spike building/retreat, reflected shots, player/droid initialization through resurrection, duel shot behavior, and power-up collection through droid/picture-effect updates.

Power-up collection includes every action selector, queued droid acquisition during warp, laser PAL/beast behavior, surprise rewards, score effects and the original fallthrough from the rare surprise branch into `douttah`. The neighboring cheat-only comment is not used to suppress that executable path. Bonus gates include all five effect selectors, hit/miss thresholds, score displacement, speed boosts, psycho mode and success/failure scene-pointer publication. Their actual drawing and later scene execution are separate obligations.

The direct dispatch check exercises every newly connected update-table route against its original target, in addition to the earlier basic-route matrix. `native-contracts.json` records the complete 41-entry table with original addresses and native files. Unknown selectors and devices continue to throw. No emulator fallback, collection renderer, visual enhancement or timing change was introduced.

The last capture expansion exposed two invalid test preconditions: a missing player/shield link in a duel fixture, and uninitialized extended bullet slots after a power-up enabled droid firing. The original routines crashed or waited indefinitely under those synthetic states. The fixtures now supply their actual caller prerequisites; native behavior was not changed to hide either failure. Comparisons also corrected incoming constructor flags, a word-versus-long warp pitch shift, and flags from a single-register restore in the gate speed helper. No mismatching output bytes were excluded.

## Geometry and vector renderer checkpoint

The separate geometry matrix has **9,560 original executions**. It covers `initvo`, `make_vo3d`, `make_vo2d`, `extrude`, `make_claws`, `make_webs`, solid priority insertion through `draw`, the shared vector-preparation entry tails, and `drawweb`. It compares all declared buffer/table bytes, return CCR and semantic pointers. The 3D builder retains zero termination on any coordinate, colour persistence across connections, the original count convention, and `(vertex_ptr + 4) & ~3` allocation. The 2D builder retains partial-word extent initialization. Web extrusion retains original signed word coordinates, near/far connectivity, lane links, closed/open behavior, start-position fractions, orientation pointers and constant centre overrides.

Draw preparation mutates the original instance angles, copies the 48-byte instance header and publishes translation, colour, scale and selector. Positive-vector tests stop at the original `gpurun` entry and record the handoff; negative-header tests return after actual priority insertion. This is an explicit bounded CPU contract. Integrated GPU fixtures separately execute the original constructors and complete draw calls. Native runtime code returns a submission description; it does not silently skip a requested GPU operation.

GPU shared RAM is now represented as data alongside main/DSP RAM. It stores original headers, inputs, caches and matrices. It does not execute GPU instructions, and GPU control/MMULT/blitter registers are not silently emulated by this data container.

The fast transform helper has **2,048 original GPU comparisons**, covering signed low-word products, rotations, original byte sines, variable shifts, projection, depth intensity and positive/behind-plane cache reuse. The tests establish the register-shift behavior around 31/32/33 bits. Viewer matrix preparation has **4,096 original GPU comparisons**, retaining normalization after summed products rather than rounding each term separately.

The completed fast-vector renderer has **1,024 original framebuffer/cache comparisons**: 512 synthetic lines and 512 composed retail shapes, covering all eight claw sources and six additional sources. Of these, 344 frames contain actual changed pixels. The matrix-vector renderer has **512 original framebuffer/matrix comparisons**: 256 synthetic profiles and 256 composed web cases spanning all 48 retail entries (37 distinct raw sources); 248 frames contain changed pixels. Both thin/double-width and NTSC/PAL profiles produce drawn output. Counts and capture hashes are in `evidence/vector-rendering.json`; changed-frame counts establish real raster work, not exhaustive branch coverage.

The two vector kernels deliberately retain differences. The fast program caches projected/3D vertices and suppresses colour 1. The matrix program builds and combines the object/viewer matrices, transforms around the viewer offset, uses supplied viewport centres, has no vertex cache, and does not suppress colour 1. Both retain the original near-plane and viewport clipping arithmetic, inclusive line length, fractional stepping, intensity gradient, drawing order and double-width offset. Near-plane clipping retains its literal 120 Y centre even in PAL mode.

The actual `drawweb` entry selects the fast vector program when `h2h` is zero and the matrix vector program in duel mode, including its four-unit depth adjustment. A source comment that assigns all webs to the matrix program is not treated as authority over that executed branch. The native web preparation and both backend paths follow the ROM routing.

These comparisons establish completed stored images and persistent data, not full machine state. Loader caching, GPU register-bank values, MMULT/blitter registers, interrupt/foreground interleavings, Object Processor composition and displayed RGB remain unresolved. The code rejects unknown/unvalidated selectors and data bounds; no generic ISA interpreter or approximate renderer replaces missing operations.

## Polygon storage checkpoint

The camel colour-triangle entry now has 640 complete original framebuffer comparisons, including 128 verified stop-only selectors. The horse solid-object entry has 512, including 256 retail profiles covering all 48 selected mutable solid shapes. These retain the original projection, rotation, per-face order, clipped scanline behavior, inclusive rows and intensity output. `drawsolid` and `drawsolidxy` have 512 additional CPU preparation comparisons. Mutable shape bytes are restored from captured caller input; boot initialization is still pending.

These are bounded completed-storage contracts. Camel effect selectors 3/4/5, other horse selectors, general blitter behavior, draw orchestration and asynchronous device state remain unresolved. The native entry rejects unresolved selectors rather than pretending to draw successfully. See `evidence/polygon-rendering.json` for changed-frame counts and capture hashes.

## Particle, starfield, text and expansion checkpoint

Native completed-storage operations now include camel pixel expansion (256 comparisons), horse/xcamel/ox particles (1,024), llama/goat starfields (512), and stoat text/shadows (512). Text includes all three retail font maps/pages; particle fixtures include 128 composed original `drawsphere` calls. CPU pixel-explosion, particle-beam and sphere preparation add 768 comparisons. The common storage dispatcher connects validated operations and throws on unresolved pairs.

Program differences remain explicit: horse uses dynamic centres, xcamel uses fixed screen centres, ox sphere uses its original off-by-one centre/bounds, and goat's clear/starfield retain 240 rows in PAL. Remaining xcamel polygon/tiling/expansion, antelope effects, ox projections/segments, donky web/plane, CPU layered draws, Object Processor composition, audio, boot/session flow and scheduling are still open. This is not a whole-game/playable claim. Counts and capture hashes are in `evidence/effect-rendering.json`.

The expanded storage dispatcher now also routes all xcamel selector families, with selector 1 explicitly limited to validated interior bounds. Additional xcamel comparisons cover colour/single-colour triangles, screen-space expansion that copies zero words, tiling and true default selectors. Antelope's horizontal/vertical ripples, Mandelbrot and sine/default paths have native storage implementations and a dedicated original-output fixture. Remaining antelope scale/rotate/perspective/voxel, ox projection/segments, donky web/plane, general blitter boundaries, device scheduling and complete session integration remain open. The complete retail baseline has not yet been established.

## Meltovision checkpoint

Antelope selector 2 scale/rotate is native, retaining original fixed-point construction, source clipping, accumulated per-row sampling drift and signed CRY intensity adjustment. Its 256 isolated image cases are supplemented by four 32-frame composed `ffade` sequences. Native transition preparation and completion-counter rules are locally compared with the original CPU routines, including wrap/carry boundaries. The layer-copy/merge storage helpers are separately tested; outer `fade` entry/exit, original foreground/VBlank interaction, OP publication and complete transition/session validation remain open.

## Display construction and handoff checkpoint

Native display-list construction now includes bitmap-object packing, all nine retail object types, 13-record traversal, RMW/transparency postfixups, stop lists and startup list initialization. Buffer publication preserves ready/sync gating, the original swap order, negative `db_on` behavior and displayed-data pointer packing. Six additional sets of 256 original CPU comparisons include the composed `xlst` copy/rebuild/publication sequence. All are bounded data contracts; actual OP pixel composition, `dowf`, remaining Frame processing, timer/input/audio events and complete scene/session execution remain unfinished.

## Input and audio-control integration checkpoint

The frame's PAL/NTSC music gate is native and checked at real audio-call/bypass boundaries. Rotary phase decoding and the original sensitivity rise/decay are native with complete four-phase transition fixtures. Relative/absolute volume, NOFADE and both fade directions are reconstructed from encoded driver instructions and compared against original CPU execution. These close additional frame/pause/menu dependencies; raw input acquisition, full Frame dispatch, the tracker, DSP mixing and complete game/session validation remain open.

## Cartridge settings and timer input

Retail EEPROM wrappers, including checksum recovery through region initialization, match 96 word-device comparisons. Both controller matrices, press edges and timer-driven rotary accumulation match 1,024 comparisons against the original timer branch. Standard pads scan both players each timer call. Rotary mode scans buttons every eighth call and samples each enabled rotary player on every call. Host save-file persistence, physical input bindings and the interrupt scheduler remain open.

## Boot, frame interrupts and stereo audio

The native cartridge entry reaches interrupt installation in both video regions. The foreground then initializes saved settings, high scores, key records, lives graphics, sine table, screens and model pools. Two controlled runs compare that state at title reset entry. Frame comparisons cover 4,096 complete interrupt invocations with selected callbacks and ordered device writes. Foreground menus, additional callback targets, scanout and full sessions remain open.

All seven soundtracks match the original tracker for 16,384 ticks each, including every order and at least one loop per song. The six-voice mixer matches the DSP in 4,096 controlled samples and 265,216 consecutive samples across seven passages with sound effects and fades. The combined test drives a fixed number of serial events per tick. It establishes sample values and progression under that schedule. Free-running PAL/NTSC playback and host audio delivery still require validation.

Title reset now includes sound cancellation, the theme request, saved level selection, regional offsets and controller release before choosing the version screen or options. On the version-screen path the comparison extends through its foreground draw: both transparent bitmap records, the retail 2000 artwork, three centered text draws, GPU parameters and all three screen buffers match at entry to the attract loop. A second comparison continues through all 254 title publications and the 151-publication fade. It checks three screen buffers and associated RAM at 37 boundaries, including consecutive frames, the title handoff, the overlay merge and the return to the scene selector. Display publication and the fade counter are driven on a controlled schedule. Final scanline composition and free-running scene timing remain open.

## Web selection and wave setup

Both retail entries, setweb and sweb, are native. They bind the selected web and lane tables, initialize the wave generator and object pools, apply mode and regional difficulty values, paint the web, update mutation probabilities and generate all 256 stars. The comparison covers 320 consecutive setups including all 100 numbered Tempest 2000 levels, the later wave-table sentinel, classic wave wrapping and duel selections. A separate 128-case comparison covers the donky star plane used behind the high-score table and in bonus scenes. Its solid web operation is covered by the drawing comparisons below.

After the title fade the original timeout route reaches the high-score table. Native foreground drawing matches its lettering, rotating web and eleven overlaid star planes across a 32-publication run, ending when player two presses fire. A separate comparison covers 64 consecutive HUD updates including leading zero suppression, remaining lives, warp indicator triangles and animated message text. All 18 object draw callbacks plus the negative-type pixel route now have native implementations and 76 direct comparisons through the retail draw-list traversal. Checks include RAM, GPU inputs and completed pixels. The splatter shot takes a position from its caller. The separate priority renderer passes 162 cartridge comparisons covering all 27 entries across six scenarios. The two duel views traverse paired objects in opposite orders. Tests compare the completed framebuffer, GPU parameters, projection centers, and reclaimed list entries. Sixteen additional calls through the head-to-head drawing entry match both web projections, foreground objects, screen pixels and the two score-strip erasures. The regional demo prompts also match through the original HUD drawing tail. Another 96 full drawing calls cover solid webs, including close clipping and hidden webs.

## Life entry, gameplay and display

Three independent 512-update comparisons run from the retail life initializer through web arrival and live play. One follows both duel views. Another drives the complete foreground wait, vertical interrupt and display publication sequence with controlled input. The foreground run compares three screen buffers at 32 checkpoints. A fourth run enters the exploding-player callback on update 300 and follows the cartridge through the camera retreat, explosion, life deduction and termination flag. The trigger is supplied by the fixture. A separate 512-update comparison starts at the retail post-level-selection entry, initializes the score and lives, plays through death and returns to the next life through the outer game loop. Another exercises pause and resume. Enemy collision detection has its own comparisons.

A separate 1,024-update run signals an exhausted enemy wave, then lets the foreground and interrupt code advance through departure, hyperspace, a level change and arrival. It regains active play on the next web. Native and cartridge outputs agree at 64 three-buffer checkpoints, including both animated lines of the recharge message. The fixture uses a single living claw and normal web travel. Bonus warp takes a different route.

The Object Processor comparison covers 256 bitmap lists and the 128 observed pixels of each line. Native descriptor writeback, the individual decoded bitmap and the composed Jaguar line buffer match the emulator. This includes reflected, transparent, palette, CRY and additive cases. All 65,536 CRY colours match the emulator’s RGBA readback. A full gameplay display comparison is described below. Free-running clocks, full bonus and menu routes, and boot-to-play host integration remain open.

The option-menu foreground now draws the rippling Atari image, rotating-color pyramid selector, heading and menu rows. Thirty-two original foreground draws match both screen buffers and the resulting GPU parameters. This checks the game-type and settings display independently of entering and leaving those screens through the full menu hierarchy.

## Level selection into play

A single 1,024-update run starts at the original level-choice wrapper, advances and reverses the web selector, confirms the selection, plays the complete fade, starts a life and reaches combat. Both screen layers, the starting bonus, web rotation, camera motion and star pattern are driven by native code. At 64 checkpoints all three stored framebuffers match. At the last checkpoint the native Object Processor follows the real display list and composes a 384 × 240 picture. All 92,160 pixels match BigPEmu’s live Jaguar line buffer. The frame has 1,250 distinct CRY colours. This is a controlled NTSC run, with input and vertical interrupts supplied at known boundaries.


## Game selection, superzapper and bonus graphics

The default game-type selection now leads through both fades, web selection and combat in one 1,024-update comparison. The menu implements the alternative game choices and configuration pages. The continuous default run does not exercise every menu branch.

Sixteen original world draws exercise the enhanced superzapper, including both players and a missing linked claw. The two bolts use different rail endpoints. Fractional endpoint coordinates preserve the upper register words left by priority drawing. The comparison checks every stored framebuffer byte and the final GPU coordinates.

All five selectors of the ox GPU program have native implementations. The ground plane and segmented tunnel have 64 original framebuffer comparisons apiece. The three rotating point models have 96 comparisons in the particle suite. These are drawing tests. The integrated bonus course comparisons below exercise the gameplay and scoring drivers.


## Title reset and the self-playing demo

From a cartridge-initialized machine state the native foreground follows title reset, opening animation, game-type selection and web selection into combat. A 1,280-update comparison checks 80 checkpoints of the three framebuffers. A second run leaves the title unattended, cycles through high scores and the rotating credits, and presses fire in the credits. It matches 1,984 updates through the return to the options menu. A third supplies no input for 2,688 updates. The original chooses the demo web and drives the claw into combat. Native memory and all 168 framebuffer checkpoints agree. These runs control the vertical interrupt schedule and start after the hardware and asset initializers. The initializers have independent comparisons.

The title run starts before the first music module has been initialized. The original tracker then briefly interprets low RAM as pattern data. This exposed the cartridge's tremolo and sample inversion paths. Its inversion routine advances a sample pointer but inverts a byte in the channel record. Native behavior follows the encoded destination.

## Bonus courses and end-of-game routes

Four 2,048-update runs enter a bonus during web departure and return to ordinary combat. The first flies through the ground-plane course and misses. The second takes a winning gate on the psychedelic course, earns the award and skips four webs. Two further runs exercise the tunnel, including continuous steering, the moving ring targets, trail growth and contraction, collapse, and the winning celebration. For the two wins the fixture positions a gate or shortens the tunnel command count in both programs. It then follows the original decision, rendering and scoring routines without further intervention. Each run checks the tracked RAM and 128 checkpoints of all three framebuffers.

A 1,792-update run follows the final death through Game Over to the rankings. A 2,176-update run qualifies first and follows initials, fireworks, winner text and the ranking display. A 2,560-update run selects Duel from the original menu, completes a seeded round, plays the rematch, displays the final result and returns to the title. A 2,432-update run seeds the last campaign web and follows the Beastly unlock, interactive shaded polygons and Game Over. A 1,280-update run confirms cartridge-save reset, writes the test EEPROM and enters gameplay from the restored defaults.

## Natural timing and original blitter workload

In NTSC combat, 469 interrupt entries and 2,781 GPU submissions produce 128 exact consecutive pictures. PAL has a separate 128-picture comparison with 280 active rows. The 68000 takes interrupts inside draw preparation as well as during GPU waits. For example, a PAL effect can retain the previous X while taking Y and Z after a gameplay interrupt. Both tests begin from one snapshot and preserve intervening native state.

A passive bus trace matches the native renderer on 8,192 consecutive combat blitter commands. Separate controlled measurements cover 420 combinations of command, dimensions and transfer mode. On this BigPEmu build the observed 16-bit copy operations take 15 master cycles per pixel and fills take 5. Phrase mode processes four pixels for that cost. The observed command-to-idle time includes up to 160 additional cycles for the 68000 store and polling code. These timings concern BigPEmu.

The PAL opening matches 64 successive pictures and drawing fences using only its first foreground start time, native transfer dimensions and regional clocks. For NTSC, the same transfer-only experiment first selects the wrong feedback-completion refresh on picture 11. The separate reference-timed test matches all 64 NTSC pictures. Whole-game foreground timing remains open.

The two perspective and voxel GPU selectors also match a direct 64-case original-execution comparison, including column heights and framebuffer storage. The 6,144-case tracker dispatch fixture covers all sixteen primary commands and all sixteen extended commands, with additional extended tick variations.

Camel selector 5 loads its jump target from the immediate operand at GPU address `$F03020`. The encoded target is `$F0368A`. The retail loader copies exactly `$68A` bytes to `$F03000`, so that target is the first address outside the image. No independent Camel routine exists at that entry. The native dispatcher diagnoses this dependency on previously resident GPU RAM if asked to run that selector.

## Desktop and long campaign verification

The desktop application starts with the retail cartridge and persisted EEPROM. Its own device clocks drive controller polling, stereo audio, foreground work and scanout. A cold-start test plays into combat using timed button presses in each region. Original combat acquired a new picture every two refreshes in the measured NTSC and PAL passages. GPU and CPU work times are measured models, so this establishes cadence in those passages.

The controlled campaign tour compares 68,500 updates through Beastly unlock using the cartridge's level-skip control. It exercises normal web indices 0 through 98 and compares all three framebuffers at 535 checkpoints. The separately directed final-web entry exercises index 99 across 1,536 updates. A combat campaign shortens wave duration, allows ordinary collisions and life loss, and matches 74,575 updates through game over with 582 triple-framebuffer checkpoints. Those comparisons supply the original update boundaries. A separate cold-start comparison reconstructs initial RAM from ROM and checks 1,280 updates into combat.

In the tunnel bonus, the original GPU projects points even after a ring moves outside the screen. A separate 192-case timing capture varies arc density and position. The first 128 cases isolate visible and clipped costs. The last 64 progressively move rings across the edge. The maximum difference between measured and native drawing time over the full set was 1.82%.
