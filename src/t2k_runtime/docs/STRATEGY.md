# Tempest 2000: complete retail-ROM reconstruction strategy

## Objective and authority

Reconstruct the supplied retail game as a native program, including its original logic, renderer, audio, boot/menu flow and game variants. Establish a trustworthy complete playable before changing precision, update frequency, controls, pacing, graphics or UX. Internal integration and automated runs should happen throughout the work; a succession of user-facing partial playables is not the work order.

The Tempest Collection renderer and game-specific patches are out of scope. Prior code, comments, symbol names and annotations may suggest where to investigate, but do not establish behavior or completion. A familiar-looking effect is not sufficient evidence that a replacement is correct.

The execution reference is the original ROM in the isolated, unenhanced BigPEmu setup. The implementation reference is the actual instruction stream and its observable state transformations. When those disagree with a comment or previous implementation, investigate the instructions and reference execution. An unexpected emulator result is also subject to investigation rather than automatically becoming an intended game rule.

## What is known from bytes

The assembler objects can now be relocated and laid out to rebuild **all 2,097,152 bytes** of the user’s cartridge with **zero differences**. `tools/verify_rebuild.py` checks the complete image, resolving 4,734 relocations. The report is `evidence/rom-rebuild.json`.

This is stronger evidence than the earlier symbol/pointer spot checks. It lets us use the assembly as a readable encoding of the verified ROM instructions. It does **not** verify the prose comments, routine names, intended algorithms or native translations. The original assets and encoded binary modules also contribute to the complete byte match.

Current inventory:

| Surface | Evidence and scope |
|---|---|
| Main 68000 code | 12,986 instruction starts identified from assembled listings, decoded from ROM-matching bytes; excludes opaque encoded audio code |
| Candidate native entry regions | 506 candidate entries from direct calls, taken code addresses, declared pointer fields and a few reviewed shared-entry anchors; **not a definitive function count** |
| Direct calls | 975 static direct-call sites, 253 destination addresses, including RAM audio entry addresses |
| Indirect transfers | 25 calls and 19 jumps; all 44 sites have an identified candidate source domain, but closure still needs review |
| Function-pointer tables | 22 reviewed tables containing 171 entries, including aliases/repeats |
| Mutable callback slots | Seven principal slots; constant writes establish lower bounds, not necessarily every target |
| GPU programs | Nine loaded programs, 37 defined selector branches; every assembled program payload matches the ROM |
| Audio | 16 retail API jump entries, 14 distinct destinations; 8,696 encoded bytes and an 868-byte DSP payload |
| Original audio object | 534 symbol records with eight-byte names; includes constants, variables, aliases and code names, **not 534 functions** |
| Condition-code contracts | 38 immediate call-then-condition consumers identified, including collision calls; a lower bound on all flag liveness |

The machine-readable records are under `inventory/`. Candidate lexical owners are indexing aids, not verified function boundaries. Branches into shared tails, fallthrough entries and flags returned to a caller must be reviewed before deciding a native function’s contract. Hardware-operand counts only see direct addressing and do not close register-indirect MMIO behavior.

## Complete functional inventory

`WORKPACKAGES.json` records entry addresses, dependencies and completion contracts. The functional surfaces are:

1. **State and arithmetic.** Original startup data, ROM tables, word/byte overlays, signed extension, arithmetic wrap, multiply/divide behavior, partial-register writes and random-table consumption. The ROM and its imported data remain authoritative; object structures are not replaced with guessed modern equivalents.
2. **Allocation and lifecycle.** Active/free object lists, priority lists, insertion/removal, allocator limits, deletion markers and traversal order. Physical pool size, `ofree` and the `afree` spawning budget are separate quantities. The original initializes 64 pool records but uses its own counter conventions; a container’s size is not an equivalent substitute.
3. **Player and combat world.** Both player callbacks, rotary/pad branches, firing, jump, respawn, death, snatch/zap behavior, projectiles, collision tables, scoring, AI droid and head-to-head rules. Player behavior is coupled to enemy motion, collision and cleanup, so these form an integrated dependency cluster rather than an isolated demo milestone.
4. **Enemies and nested behavior.** All 41 `run_vex` entries, the 12 `inits` factories, flipper/rail/stopped modes, tanker contents, spikers, spikes, fuseballs, pulsars, adroids, mirrors, duel balls/generators, projectiles, particles, gates and power-up handlers. All submodes, transitions and failure/cleanup paths count, not just a visible normal-play branch.
5. **Waves and progression.** The active spawn generator, wave data interpretation, timers, resource pressure, web/level selection, progression, lives and score thresholds, keys and difficulty flags. The actual `init_wave` and `run_wave` entry instructions branch to newer generator paths; the older interpreter behind those branches must not be mistaken for the active implementation just because it has extensive comments.
6. **Geometry and camera.** Web construction, extrusion and lane endpoints; position/velocity and open/closed-web handling; camera transforms, view modes, original lookup tables and PAL adjustments. `domove` includes geometry and colour/state writes beyond the already tested velocity helper.
7. **Boot, menus and session control.** The true cartridge entry/startup state, original options, level select, attract demos, pause/unpause, game/session transitions, game over, score entry, completion screens and EEPROM-backed settings. No direct jump into a convenient gameplay state substitutes for this flow.
8. **Bonus and transition sequences.** Each distinct bonus minigame, input/motion rules, success/failure/exit state, gates/icons, warp and level travel, death and victory transitions, feedback histories and music changes. All original modes and two-player variants remain in scope.
9. **CPU draw preparation and traversal.** All 18 `draw_vex` and 27 `solids` table entries, shape tables, ordering, numeric/text routines, object priorities, camera-relative preparation and memory mutations.
10. **Retail GPU operations.** All 37 selector paths described below, their helpers and persistent/nonpixel outputs. Shader names are labels, not contracts.
11. **Blitter and stored images.** The fill/copy/merge, clipping, integer stepping, intensity/Gouraud, transparency and source/destination behaviors actually used by the ROM. Implement those as native routines. A generic Jaguar ISA emulator is not the goal.
12. **Object Processor and final image.** List construction, bitmap/HUD/sprite composition, transparency/RMW, list termination/branches and screen swapping as used by the game. Stored buffers and visible output are different test surfaces: the main buffers allocate 384×280 16-bit storage even where the visible region is smaller.
13. **Audio.** The game-facing command API, tracker/sequence behavior, sample voices, priorities, pitch/volume/fades, channel state, DSP mixing and sample cadence. Original MOD/sample assets are used; music is not replaced with prerecorded tracks. Any standard library would need to match the custom driver’s observed behavior rather than stand in for unfinished reconstruction.
14. **Input and cartridge state.** Original pad and rotary decoding, history/edge handling, timer relationships, original option/cheat behavior, persistence and reset/checksum handling. Hardware serial signaling can become a native EEPROM service if all game-visible results and completion ordering are preserved.
15. **Scheduler and integration.** VBlank, timer/input/music events, foreground continuations, draw request/completion, list ownership and framebuffer publication. This is the glue across all the above, not a generic update-then-render loop chosen for convenience.

The four original menu choices—Traditional, Tempest Plus, Tempest 2000 and Tempest Duel—are evidenced by the retail option data and branching code. AI/team choices, duel match rules, difficulty/unlocks, PAL/NTSC, controller modes and all bonus paths expand the validation matrix. These are part of the retail game’s scope, not new features.

## Rendering: reconstruct our own baseline

The native baseline should implement the original game-specific drawing operations and their exact integer/CRY16 state semantics. Start with faithful native pixel and geometry routines at the original coordinate/storage conventions. This is a permanent reference-quality implementation, not a temporary renderer to discard. Performance and enhanced resolution come later; no collection-renderer fallback is allowed.

The nine loaded program interfaces are:

| Program | Actual selector paths |
|---|---|
| `llama` | 0 undraw; 2 vect3d; 3 starfield1; other values fall to vect3d |
| `goat` | 0 undraw; 2 vect3d; 3 starfield1; 4 view_otm; other values fall to vect3d |
| `antelope` | 0 mandel; 1 ripplewarp; 2 scar; 3 scarper; 4 voxel; 5 sinethang; 6 v_rwarp; other values fall to sinethang |
| `camel` | 1 poly; 2 pretty_poly; 3 crex; 4 rex; 5 polyo2d+2; other values fall to poly |
| `xcamel` | 1 poly; 2 pretty_poly; 3 tile16; 4 rex; 5 snglpix; 6 pring; 7 pring2; other values fall to snglpix |
| `stoat` | text/glyph loop; selector is not dispatched |
| `ox` | 0 fline; 1 mode7; 2 starseg; 3 voo; 4 psphere; other values fall to fline |
| `horse` | 0 polyo2d; 1 pring2; 2 psphere; other values fall to polyo2d |
| `donky` | 0 web3d; 1 starplane; other values fall to web3d |

These mappings come from the dispatch instructions, not the comment summaries. `camel`’s interior `+2` entry, default paths and loader copy lengths are explicit obligations. `ians.gas` is present in the reference source but is not independently linked as one of these retail overlays; its presence is not evidence of a tenth active program.

A GPU operation’s output contract includes more than pixels: matrices, seeds, transformed data, shared scratch/input memory and state retained between invocations may matter. Test sequences across operation and program changes, not just isolated calls with cleared state. Determine read/write footprints and original aliasing before turning an operation into a supposedly pure rendering command.

Drawing also has simulation side effects. The draw traversal performs deferred deletion/reclamation and affects spawning capacity. Native presentation cannot invoke that traversal an extra time just to produce another displayed picture. Conversely, skipping pixel work does not justify skipping its required state changes. Preserve the original draw/update transaction until proven equivalent separation is possible.

## Timing: reconstruct ordering before choosing any modern cadence

The original has several event streams. `Frame` handles interrupt causes, display-list work and buffer exchange; the foreground `mainloop`/`db` paths wait for sync and prepare another drawing buffer. Object-list locks can suppress particular work while input/audio handling continues. Rotary configuration changes a timer divisor and samples pad input on a separate subcounter.

The NTSC music gate illustrates why code, not prose, matters: its branches produce five audio-driver updates per six VBlank visits, while PAL takes a different path. This is an instruction-derived ratio, not a newly chosen target framerate. Other counters, ownership flags and job completions need the same treatment.

Use a deterministic native event/continuation model. A wait becomes a suspended continuation that resumes at the original observable completion boundary; it does not become a host busy loop. Do not recreate original render-dependent delays using guessed fixed frame holds. Capture when jobs actually cross a VBlank and which state changes depend on completion. If a region needs a scoped device-completion cost model to preserve observed pacing, establish that explicitly from the reference rather than claiming instruction reconstruction alone proves wall-clock equivalence.

We do not need to emulate each processor instruction at runtime. We do need to preserve observable ordering and authored counters. Displaying the completed native image is separate from deciding when original game work runs. High-framerate logic, interpolation and retuned temporal effects are deferred upgrades.

## Audio is a bounded reconstruction task, not a library checkbox

The adapted audio blob contains a 68000 driver and a DSP program. The original SYN6.O retains symbol records that help locate code/data, but names are truncated and many records are constants or aliases. The DSP payload’s 868 bytes match the embedded retail payload exactly.

The retail API has 16 jump slots but only 14 destinations. In particular, slots named HALT_DSP and RESUME_DSP in the CPU source go to the same retail destination as another command. Implement the jump targets and their real state effects, not what those names suggest. Claimed channel counts likewise require checking the actual loops and memory layout.

Recover the 68000 tracker/command state first, then the DSP sample/mix algorithm and its scheduling. Validate command streams, channel state, sample/loop positions and integer mix output before the host output/resampling boundary. Capture combined music/SFX, priority replacement, silence/fade/stop/restart and PAL/NTSC timing. Optional platform audio output is not evidence that this driver has been rebuilt.

## How to translate without preserving accidental shortcuts

For each reconstruction unit:

1. Identify every entry, shared tail, branch out, return and possible indirect target from the matched bytes. A named label is not necessarily a complete function.
2. Write its live-input/output and side-effect contract: data widths, flags if consumed, global/object fields, pointer relationships, RNG consumption, emitted drawing/audio work and scheduler dependencies.
3. Capture original executions from genuine reachable states. Add synthetic boundary fixtures separately for arithmetic edges, allocation failure, alternate modes and branches absent from the scene corpus.
4. Translate into native game/state operations with explicit integer semantics. Use typed views over stable original-layout state where that keeps byte/word overlays and pointer identities reviewable. This does not require a runtime CPU interpreter or host pointers masquerading as original addresses.
5. Compare outputs and modified state against the original before composing with native callers. Do not hide writes or flags under a blanket comparison mask. A mask needs a documented reason and evidence that the omitted value is irrelevant at that boundary.
6. Validate the enclosing chain and session after integration. Private fixture success alone is not a completed subsystem.

There are already 38 immediate cases where a call’s condition codes control the following instruction; collision routines account for many. A naïve C++ return value is not automatically equivalent. Also preserve partial-register/word writes until all uses show discarded bits are unobservable. The existing claw test verifies selected state outputs over 19,712 cases; it does not establish all registers/CCR or the full player callback.

Bulk generated translation may assist indexing or mechanical arithmetic, but it does not close missing services or establish the high-level contract. Unknown paths must stop validation with an address/context report. No blank draw, default success, generic no-op or shipping emulator fallback can stand in for an unfinished operation.

## Dependency-led work order

The best unit of progress is a closed subsystem, not a playable slice:

- **Close the reference and state model.** Full byte rebuild is now done. Finish indirect-domain/entry analysis, field layouts, numeric semantics, RNG, assets, pools and callback contracts. Audit buffer/event ownership here, not at the end.
- **Build the coupled world logic.** Complete object update/deletion machinery, player/projectile/collision behavior, all enemy submodes and factories, score/life/power-up effects and the active wave generator. These parts reference each other and should be validated as a coherent cluster.
- **Complete the independent device-facing implementations.** Own blitter/CRY16 routines, all retail GPU selectors, draw preparation and OP composition; own audio driver/mixer and original input/persistence services. Start these early enough that hidden dependencies emerge while world logic is being closed.
- **Reconstruct full flow through original continuations.** Boot, all original menus and variants, every bonus/transition/death/completion path and the original scheduler. Integrate headlessly/internal-only as these become executable; do not postpone integration until every leaf is written, and do not expose a shortcut into a chosen level as the finished driver.
- **Close whole-game validation.** Repeated runs from reset, captured reachable snapshots and resume/replay; every original mode, all data-defined webs/waves/enemy families and all state transitions. Investigate any state, event, sound or image disagreement. Only then call the native game trustworthy and turn to user-directed upgrades.

This is not a strictly linear chain: world logic, device operations and flow have interfaces that need to be understood together. `WORKPACKAGES.json` records responsibility/dependencies, not a promise that a package is behaviorally complete while its dependencies remain mocked.

## Validation and the definition of complete

Maintain separate coverage dimensions:

- **Static:** every registered callback/selector and every indirect target domain is accounted for; no unclassified reachable entry remains. Linked but dormant code is not excluded just because it went unobserved. Any proven retail-unreachable or genuinely unlinked material is explicitly recorded with evidence.
- **Local:** reference-backed memory/output contracts, flag-sensitive branches, numeric boundaries, lifecycle mutations, failure paths and stateful rendering/audio sequences.
- **Integrated:** coherent original event order; matching state, RNG progression, emitted commands and full stored/visible image results through real scenes. Audio has its own pre-host state/sample comparison.
- **Whole game:** reset-to-menu, all original game/option variants, campaign/progression, every enemy/power-up/bonus type, death/retry/continue, high scores, persistence and long runs/resumes. Static asset/table coverage complements scene runs; attract-mode observation alone proves very little of this.

Counterpart failure stops the test. A completed path is not allowed to fall into an unimplemented stub and continue. Differences in reference frame boundaries or hardware timing must be understood and bounded, not relabeled visual polish. Host windows, input acquisition and audio devices can have platform adapters; they do not change the original game’s rules.

The first native playable is an outcome of this reconstruction, not the schedule’s target. Enhanced resolution, widened viewports, higher logic rates, rewritten controls, new menus and artistic effects are outside this phase.

## Relative scope

Compared with Tempest 3000, much less of the initial work is discovering an obscure instruction stream: we have a complete byte-matching assembly encoding and independently usable emulation probes. The remaining work is still substantial conversion and validation. More of the risk is in shared 68000 state/flags, render-coupled lifecycle, multiple original modes and the separate sound driver than in a lack of named entry points.

Compared with a narrow single-mode reconstruction, this game has more interacting rules and device-facing paths to close. That argues for a long, internally integrated reconstruction effort with a persistent coverage ledger, rather than accelerating visible gameplay while the other modes, effects or audio stay provisional.
