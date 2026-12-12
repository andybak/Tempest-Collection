![Tempest Collection](res/github/header.png)

# Tempest Collection

## 2.0 highlights

- **Tempest 2000 goes native.** Frogacuda's native PC port of Tempest 2000, which we have worked on together, is now
  the default: no emulator, the game's own code rebuilt in C++, drawn in our Remaster look with the CRT++ tuning.
  Five save-state slots that replay the game exactly, three stick modes, and settings that keep the Steam Deck at its
  full 90 Hz. The emulated Jaguar version is still there, one press of up / down away.
- **TEMPEST 2500, or Space Horse** - a brand new user mod that mashes up Tempest 2000 with Jeff Minter's VLM-1, the
  Jaguar CD's Virtual Light Machine. The light synth runs natively behind the web in place of the starfield, dancing to
  T2K's soundtrack: a new effect every level (Y swaps it in play), steered by your claw, swallowed by a black hole as
  you warp out and slammed back in on the next web. It needs the free `VirtualLightMachine.jag` (see below).
- **TxK on PC, included.** The rare 2015 PC beta of TxK - Llamasoft's PC version, cancelled before release - comes
  with the collection, thanks to Frogacuda, who found it, opened the January 2015 TxK VR demo up to the full game
  and made it run in 2D and in VR. Our helper adds a settings menu, save states, button remapping, PlayStation pads,
  a PS Vita-style camera and field of view, the PS Vita's warps and bonus rounds, your name on the high-score boards
  and, new in 2.0, spinner / mouse controls. No PS Vita or emulator needed.
- **Spinner / mouse controls in every Tempest.** USB spinners, trackballs, a mouse, or the Steam Deck's and Steam
  Controller's trackpads turn the claw in Tempest (1981), Tempest 2000 (native and Jaguar), TEMPEST 2500, Tempest
  3000, TxK (PS Vita and the 2015 PC beta) and Tempest 4000 - alongside the pad, so you can mix the two. TxK and
  Tempest 4000 add a top speed (Unlocked by default) and five remappable mouse buttons.
- **Bug fixes and quality of life**, among them:
  - Tempest 4000 with Steam Input (Steam Controller): the mouse buttons work, and the launcher gets the pad back after
    the game; an option to skip the Atari video at start-up.
  - Native Tempest 2000 on the Steam Deck: much lighter GPU and CPU load (render resolution, antialiasing and frame cap
    settings), and the bonus-round clouds and rings draw under Proton.
  - Tempest 3000: a spinner direction setting, and a calmer default pace (gameplay and level-end travel at 20 ticks a
    second).
  - TxK PC beta: the FX volume fader works (the demo saved it but never used it).
  - Fixed crashes: native Tempest 2000 quitting to the title from the pause screen, and TEMPEST 2500 on quitting.

This is the latest in a series of collections made to bring the lost games of Jeff Minter (aka Llamasoft) to modern PCs,
following our earlier releases of the iOS [Minotaur
Project](https://github.com/jedeyesniv-art/MinotaurProjectRemastered) and [Llamasoft's Atari ST
games](https://github.com/jedeyesniv-art/Llamasoft-on-the-Atari).

This project follows a line of thought I call **Emulation++**. It is not a decompilation or a recompilation: the games
in this collection run on a heavily modified form of emulation, in which our layer catches and interprets many of the
calls the game makes, such as its visuals and controls. This gives us much greater freedom over the presentation without
changing anything about the original game.

**Update:** since initial publication, this collection now includes PC native ports of Tempest 3000 and Tempest 2000
and the rare PC Beta for TxK thanks in large parts to the efforts of [**Frogacuda**](https://github.com/Frogacuda).

The project began as a simple investigation into the workings of Tempest 2000, to see whether it could be given a
sharper vector look - the Jaguar was never capable of the smooth presentation the game begs for. The vector lines and
the web fill are now redrawn as new, crisp lines that scale to your display and frame rate. The controls were adapted
from d-pad to stick and carefully tuned by hand to give the best experience possible. The game has been adapted to
widescreen, and the look is complemented by our custom CRT++ filter. Every improvement can be turned off if you wish.

**Update (2.0):** Tempest 2000 is now native too. Frogacuda's native port of the game, which we have worked on
together, is the default, drawn with our Remaster look and CRT++ tuning; the emulated Jaguar version is still there,
one press of up / down away. It also brings something new: **TEMPEST 2500, or Space Horse**, a user mod of native Tempest
2000 with Jeff Minter's VLM-1 light synth playing behind the web in place of the starfield, following T2K's music and
steered by your claw.

Once this was done, fans of the series asked whether I was going to cover the other games in the series too, so I began
to look into it. The PS Vita's TxK was an obvious choice given its rarity, and it was easy to include through the Vita3K
libretro core. Very little work has gone into improving this already excellent game, but you can raise its resolution if
your machine is capable. On the Steam Deck it needs to run at native resolution. **Update:** we've taken PS Vita
emulation about as far as we can with performance updates, but Frogacuda has provided us access to the rare PC Beta of
TxK before it was cancelled and after some negotiation was followed by Tempest 4000. The PC beta now includes save
states and performs very well. Please let us know of any bugs.

The real discovery of this project was Tempest 3000 on the Nuon. Before starting, I wasn't even aware it existed, so
finding out about it was exciting enough on its own. The Nuance emulator has recently reached the point where the game
is fully playable, although early tests proved it challenging to get running at all, and the game generally needs a very
powerful computer to give good results.

**Update:** the first release of this project was a mix of emulated gameplay with a redrawn renderer on top, along with
various hacks to help performance. **Frogacuda** (who is working on an excellent port of Llamasoft's Minotaur Project:
[OpenMinotaur](https://github.com/Frogacuda/OpenMinotaur)) has very kindly given us a fully native PC port of Tempest
3000 that hooks into the work already done and improves on it by several orders of magnitude. All thanks and respect are
due to him!

Tempest 3000 can be found online as an ISO file; this project also includes a tool that unpacks and compresses it to
make better use of disc space.

At this point, Tempest 3000 is highly playable, incredibly beautiful and runs fantastically well. The general feel of
the game is configurable, since the game's speed is set by its internal frame rate. The original game probably ran at
around 30 fps; I prefer it slightly slower, but this is up to you. Testing shows that it plays very well on the Steam
Deck too.

The original 1981 arcade Tempest is also included, through MAME emulation, with some added work to thicken the vector
graphics and make better use of modern displays.

For completeness, Space Giraffe and Tempest 4000 are there too, through Steam. If you own them on Steam, this collection
will not only launch them but also patch them to play better on modern systems. Both games take on your system's
resolution and refresh rate; for Space Giraffe this makes it fullscreen, and for Tempest 4000 it also fixes a bug where
the music would not play on the Steam Deck.

This project was made using AI as a tool, but it has been extensively curated and tuned by a human. Claude's release
notes follow, with more detail.

---

## Release notes

*Written by Claude (Anthropic's AI model), which wrote most of the code in this project under the owner's direction.*

### What you get

One launcher, `TempestCollection.exe`, with the six games in release order. Pick a game with left / right and press A;
each game opens full screen and comes back to the launcher when you quit. Back (View) on the pad opens each game's
settings menu, which pauses the game.

| Game | System | How it runs |
|---|---|---|
| Tempest (1981) | Arcade | MAME core, with our own vector renderer |
| Tempest 2000 (1994) | Atari Jaguar | Native port by Frogacuda with our Remaster look (default), or the Virtual Jaguar core + our native renderer |
| TEMPEST 2500, or Space Horse | (new) | Our user mod: native Tempest 2000 with Jeff Minter's VLM-1 light synth in place of the starfield |
| Tempest 3000 (2000) | Nuon | Native reconstruction by Frogacuda + our GPU renderer |
| Space Giraffe (2008) | PC | Your copy (Steam or elsewhere), started and patched by the launcher |
| TxK (2014) | PS Vita | Vita3K core |
| TxK (2015 PC beta) | PC | The January 2015 TxK VR demo opened up to the full game, in 2D or VR: Frogacuda's mod + our helper. **Included** |
| Tempest 4000 (2018) | PC | Your copy (Steam, Amazon, GOG...), started and patched by the launcher |

The last panel, **More Llamasoft**, lists Jeff Minter's games on Steam, our other collections and Frogacuda's
OpenMinotaur.

### You need to bring your own games

The collection contains **no game data, ROMs, disc images or firmware**. Put your own copies in the `game` folder next
to `TempestCollection.exe` (the PS Vita firmware goes in `vita_firmware`). Until a game's files are there, the launcher
greys that game out and tells you exactly which file it is looking for and where it goes.

| Game | What to put where | Notes |
|---|---|---|
| Tempest (1981) | `game\tempest.zip` | The MAME romset (MAME 0.289 or later). Rev 3 is played; a merged set (with `temptube`) also offers Tempest Tubes in the game's menu. |
| Tempest 2000 | `game\<name with "Tempest">.jag` (or `.j64`) | Tested with the 2 MB cartridge image, MD5 `602bc9953d3737b1ba52b2a0d9932f7c`. Both the native and the emulated version play it. |
| TEMPEST 2500 | `game\VirtualLightMachine.jag` (as well as the Tempest 2000 cartridge) | The light synth: download `VirtualLightMachine.jag` from mwenge's [vlm releases](https://github.com/mwenge/vlm/releases) (free, built from the published VLM source). |
| Tempest 3000 | `game\<name with "Tempest">.iso` or `.mdf` | A DVD `.mdf` is read directly (the `.mds` beside it isn't needed). On first start the launcher offers to compress it (743 MB -> ~196 MB, about a minute), then to delete the original. |
| TxK | `game\PCSB00494\` (the game folder: `eboot.bin`, `sce_sys\` ...), or the PSN package `game\<name>.pkg` with its licence beside it (the zRIF text in a `.zrif` file, or `work.bin` / a `.rif`) | Tested with PCSB00494 (Europe). Packages: Europe or USA (PCSE00397), opened by the Vita3K core itself; not yet tested with a real licence. |
| PS Vita firmware (for TxK) | `vita_firmware\PSVUPDAT.PUP` and `vita_firmware\PSP2UPDAT.PUP` | Both are free downloads from Sony's PS Vita system software pages. Installed automatically on TxK's first start (the `.PUP` files can be deleted afterwards). |
| Space Giraffe, Tempest 4000 | Install them in Steam, or anywhere else | Not installed? The launcher's A button opens their store page. A copy from elsewhere (Amazon Games, GOG) is found in those stores' usual folders, or choose its program in the launcher's settings (Back): "Games from outside Steam". |

Tempest 3000 needs only its disc image: no Nuon BIOS and no emulator (the game runs as native C++).

TxK's 2015 PC beta is the one game that comes with the release (`game\TxK VR Demo\`: the free January 2015 demo with
Frogacuda's TxKLauncher, his gift to the project). Up / down on the TxK panel chooses PS VITA or PC BETA (and PC BETA
VR when a VR headset's OpenXR runtime is set up).

### Requirements

- Windows 10 / 11 (64-bit) with a Direct3D 12 or Vulkan capable GPU (native Tempest 2000 uses Direct3D 11); a gamepad (Xbox layout) recommended. Keyboard works
  too, and its keys can be changed in each game's menu (Esc), CONTROLS > Keyboard (Space Giraffe and Tempest 4000 have
  their own keyboard settings).
- Steam Deck: runs through Proton (see below). Other Linux machines, including ARM handhelds (FEX), may work through
  Proton too, using Vulkan where Direct3D 12 isn't available (untested by us - reports welcome).
- Mac: runs in CodeWeavers CrossOver 24 or later (see below).

### Installing

1. Unzip the collection anywhere (it keeps its settings and saves in its own `userdata` folder).
2. Add your game files as above.
3. Run `TempestCollection.exe`. Press **Y** in the launcher to add the collection to Steam with its library art (Steam
   closes for a moment and restarts).

**Steam Deck:** copy the folder to the Deck (e.g. `/home/deck/Games/TempestCollection`). In desktop mode, add
`TempestCollection.exe` to Steam as a non-Steam game and force Proton (Properties > Compatibility). In the launcher, Y
puts the library art in place. Space Giraffe and Tempest 4000 need a one-time Steam launch option each; the launcher
shows the exact line to paste when it is missing.

**Mac (CrossOver):** unzip, put your game files in `game`, then double-click `Install in CrossOver.tie` (CrossOver
shows it as "Untrusted" because it is not from CodeWeavers' own list) and choose the unzipped `TempestCollection`
folder when CrossOver asks for the installer. CrossOver copies it into a new bottle and lists Tempest Collection there
as a launcher. Game files added later go in the bottle (Open C: Drive > Tempest Collection > game).

### Per game

**Tempest (1981)**
- MAME 0.289, cut down to just the Tempest driver. The vector beams are drawn by us, not MAME: thick, glowing,
  sub-pixel lines at any resolution, with wide-screen framing.
- Stick or d-pad spins the spinner (with a curve for fine control).
- Spinner / mouse controls alongside the pad (USB spinners, trackballs, a mouse or the Steam Deck trackpad as a
  mouse), in both versions: Controls > Spinner / mouse sets the sensitivity and direction; left click fires, right
  click is the Superzapper.
- Versions: rev 3 and Tempest Tubes. Save states.

**Tempest 2000** (up / down on its panel: NATIVE, the default; JAGUAR; TEMPEST 2500)

*Native* (Frogacuda's native port, worked on together)
- The game's code rebuilt as native C++: no emulator. Graphics: Remaster (the default: our look, with the CRT++
  tuning of the Jaguar version), Frogacuda's Enhanced, or Original (the cartridge's picture), each with optional
  CRT looks; frame cap, render resolution and antialiasing settings for slower machines (the Steam Deck holds its
  90 Hz in play).
- Stick modes: left / right, aim, and direct (the stick's deflection is the claw's speed); spinner / mouse controls,
  bonus rounds included; Bonus round height and Bonus round steering settings.
- Five save-state slots (a state replays the game exactly to where it was saved), 3D sound, button remapping.

*TEMPEST 2500, or Space Horse* (needs `game\VirtualLightMachine.jag`, see above)
- Native Tempest 2000 in Remaster, with Jeff Minter's VLM-1 light synth (the Jaguar CD's Virtual Light Machine,
  running natively) behind the web in place of the starfield, driven by T2K's music.
- A different light synth effect each level, Y swaps it for another in play; the claw's left / right movement
  steers it. Leaving a web pulls the light synth into a black hole, and it slams back out after the warp.
- Light synth brightness and web translucency settings; bonus rounds keep their stars.

*Jaguar* (the cartridge emulated)
- The Remaster renderer: the web, the vectors, the claw, enemies, particles, the starfields and warps are drawn
  natively on the GPU in high resolution, at your display's refresh rate with interpolated motion, and widened to fill
  16:9 and wider screens. The HUD moves to the screen corners. Renderer "Emulation" shows the original picture.
- Stick controls with two modes: left / right (tuned ramp and ease-off) and aim (point the stick at a lane).
- Spinner / mouse controls alongside the pad (USB spinners, trackballs, a mouse or the Steam Deck trackpad as a
  mouse): Controls > Spinner / mouse sets the sensitivity and direction; left click fires, right click jumps, middle
  click zaps.
- Bonus round height (Game menu): Original, or Full range - the original stops your climb at about a third of
  the way to the highest rings; Full range lets you reach every ring by pushing.
- Run-ahead (2 frames by default, during play) to cut input lag; camera view cycle on LB; quit to title from the pause
  screen.
- Clean, steady sound: a small cushion of sound is kept ready for your sound card, so it no longer runs dry every
  few seconds (heard as faint crackle or clicks, worse on slower machines and Macs with CrossOver).
- High scores and options saved (the cartridge's EEPROM), five save-state slots, button remapping.
- Cheats menu, including Beastly mode.

**Tempest 3000**
- Frogacuda's native reconstruction of the game's code, drawn by our GPU renderer, including the game's framebuffer
  effects. No emulator and no motion interpolation.
- Picture > Framerate: 120Hz (the default: up to 120 pictures a second, as many as your display can - 90 on the
  Steam Deck), 60Hz or Original. The game's speed is the same in every mode. Applies when the game restarts.
- Timing (under Controls) sets the speed of each part of the game, in ticks a second. Defaults: gameplay 20, menus 24,
  level-end travel 20, level entry 30, level clear 48, bonus sequence 36, everything else 24.
- Nuon pad layout: A fires, B fires the Superzapper, RB jumps; buttons are remappable. Stick response curve (default
  2.5) and sensitivity (default 0.9). Nudge assist: a tap of the stick moves exactly one lane, a hold sweeps.
  Mouse / trackball is another controller choice: left click fires, right click jumps, middle click zaps; the pad's
  buttons keep working alongside it. With the pad, a mouse / trackpad also turns the claw (0 = off); Spinner / mouse
  direction Normal or Reversed.
- Aspect ratio: Auto (the default: fits your screen), 4:3 (original), 16:10, 16:9 or 21:9, with the HUD placed in the
  corners.
- High scores, volume, resolution, vector style and the CRT settings; five save-state slots (at every framerate).
- Remembers the furthest level you have reached between sessions; Game > Start level unlocks a level as its password
  would. Cheats: infinite lives and Invulnerable (the game's own CHUPACABRA cheat).
- The disc compression tool (`.nuz`: the music re-encoded as Ogg Vorbis, the rest untouched).
- The sound stays in step with the game after a freeze or a hitch (it used to stay late for the rest of the session).
- No sound hiccup at level starts: the opening of each music track is decoded ahead in the background, and the
  same steady sound cushion as Tempest 2000.
- The last level password (level 129) no longer stops the game.
- If the game can't start, it says which step failed and why (printed and shown in a message box).

**Space Giraffe** (Steam)
- A small helper (a proxy `d3d9.dll`) is copied next to the game each time the launcher starts it: borderless full
  screen at your desktop's resolution and refresh rate, English chosen automatically, your flavour (Acid / Nuxx, up /
  down in the launcher) picked for you, and a stick deadzone so the menus no longer jump.

**TxK**
- Vita3K. The game's button prompts name the buttons of your pad, and follow your remapping: Xbox (Cross -> A and
  so on; Select -> LB, L / R -> LT / RT) or PlayStation (Select -> L1, L / R -> L2 / R2; Controls > Button prompts).
- Your player name on the high-score boards (Game > Player name) instead of the game's "last-logged"; your earlier
  scores take a new name with you.
- Spinner / mouse controls alongside the pad: the mouse turns the claw (Controls > Spinner / mouse: sensitivity,
  direction, top speed 15 - 90 lanes a second or Unlocked, the default). Mouse buttons are remappable to any Vita
  button or to a touch of the screen (left fires, right jumps, middle is the Supertapper). The cursor is caught while
  the game has the focus; Esc / Back lets it go.
- The touchscreen (Supertapper) is a touch screen's finger, or, with the spinner / mouse off, a left click.
- Internal resolution option (keep 1x on the Steam Deck); sharp pixel scaling and 16x texture filtering by default.
- The picture goes to the window on the GPU, and Vita3K's surface sync is off, so the busiest late levels run much
  lighter (`present = copy` in `userdata\txk_settings.txt` restores the old way).

**TxK 2015 PC beta** (Frogacuda's mod of the January 2015 TxK VR demo)
- Frogacuda's TxKLauncher runs it on the monitor (2D) or in VR (OpenXR: SteamVR, Quest Link, WMR ...); the first start
  makes a copy of the game in `userdata\txk_pc` (about 150 MB). VR works with PlayStation VR2 through SteamVR (its
  sRGB-only picture formats are picked up automatically), and pads - PlayStation ones too - work in VR.
- Our helper (`txkpc\xinput1_3.dll`, copied into that copy) adds the settings menu on Back (the game's own Back moves
  to LB, and its prompts say so), button remapping, even loudness, and PlayStation pads (DualSense, DualShock 4) with
  Steam Input on or off. The claw's hold (the PS Vita's L) is on LT, jump on RT.
- Save states in five slots, kept between sessions, with the music where it was. They load only in the copy that made
  them (a state from the PC won't load on the Deck).
- Camera: PS Vita (default) frames the web as the PS Vita TxK does; Original is the VR demo's own camera (made for
  headsets, it sits higher). Screens narrower than 16:9 (the Steam Deck) still see the full 16:9 width.
- Field of view 35 - 80 degrees (default 40; 45 as made): in the menu, or d-pad up / down in play.
- Keep the claw in view: the camera eases sideways when the claw comes near the screen's edge (5% default, 10%, off).
- Score and lives stay at a fixed distance from the screen's edges at any field of view (10% default, 15%, 5%, as made).
- Halo (Frogacuda's Tempest 4000 halo or the original dot) and game speed (75 ticks, for 75 Hz headsets).
- Spinner / mouse controls alongside the pad, as on the PS Vita TxK (Spinner / mouse in the menu): sensitivity,
  direction, top speed (Unlocked by default), five remappable mouse buttons (left fires, right jumps, middle zaps).
- Your player name on the high-score boards (Game > Player name) instead of the game's "last-logged"; your
  earlier "last-logged" scores take it too, and new scores use it at once.
- The level select offers the levels you have reached, as on the PS Vita (the 2015 demo opened levels 1 - 17,
  and an unreached one started with no lives).
- Warps and bonus rounds as on the PS Vita (Game > Steering in warps and rings; Original keeps the VR demo's):
  the warp between levels steers with inertia and up / down inverted, and drifts so you have to work to stay
  centred (or PS Vita without the drift); the rings round runs at the PS Vita's pace (the VR demo slowed it to
  about a fifth), with its steering, and the spin rings really spin the course.
- Green path bonus round: the camera sits near the middle of the tube, so you can see the wall you ride
  (Game > Green path camera: near the centre, on the tube's axis, or the original on the wall).
- The bonus round failure message matches the round ("YOU STRAYED FROM THE GREEN PATH" was shown as a missed ring).

**Tempest 4000** (Steam)
- A small helper (a proxy `xinput1_4.dll`) skips the start-up video mode window and starts at your desktop's
  resolution and refresh rate (including 4K at 120 Hz, which the game's own list can't reach).
- Steam Deck: the music now plays (the launcher points the game at the music files Proton can play).
- Screens narrower than 16:9 (the Steam Deck's 16:10): the HUD and on-screen text keep their 16:9 layout, so all
  four warp gems fit on screen (the fourth was cut off), while the play area stays at the game's own size.
- Spinner / mouse controls alongside the pad (USB spinners, trackballs, a mouse or the Steam Deck trackpad): the
  mouse turns the claw; left click fires, middle click zaps, right click jumps. In the launcher's settings (Back),
  TEMPEST 4000: on / off, sensitivity, direction, top speed (15 - 90 lanes a second, or Unlocked, the default) and
  what each of five mouse buttons does. Works with Steam Input (the Steam Controller's trackpad and its clicks).
- Skip the Atari video at start-up (launcher settings).

**Everywhere**
- One settings menu layout in every game: Game, Controls, Picture, CRT, Cheats, Return to launcher. Changes are saved
  immediately.
- CRT looks: off, CRT+ and, where the renderer allows it, CRT++ (trails, bleed, glow); fine-tune sliders.
- Vulkan: the GPU renderer uses Direct3D 12, and Vulkan where Direct3D 12 can't start (Linux / ARM handhelds under
  Wine or Proton without vkd3d-proton), so Tempest 3000 starts there and the CRT looks work. Set
  `TEMPEST_GPU=vulkan` (e.g. Steam launch options `TEMPEST_GPU=vulkan %command%`) to try Vulkan first.
- Even loudness: every game is measured and levelled to the same loudness, with a master volume in the launcher.
- Button remapping in every game's menu, and keyboard keys too (Controls > Keyboard: movement and every game
  function; the defaults are the keys each game had before).

### Known issues

- Space Giraffe: the in-game "hi-res objects" option is not remembered between sessions (a bug in the game itself).
- TxK: touchscreen input on the Steam Deck is untested.
- TxK PC beta: VR is tested by a player with PlayStation VR2 (SteamVR) only.
- Tempest 3000: at 60Hz / 120Hz the framebuffer effects (trails, zooms) are tuned approximations of the original's;
  Original framerate uses the exact per-tick effects.

### Building from source

Everything needed is in this repository: our programs (`src`; Tempest 3000's native code in `src/t3k_runtime`, Tempest 2000's in `src/t2k_runtime`, the
native VLM-1 light synth in `src/vlm`), the
heavily changed Virtual Jaguar core (`third_party/virtualjaguar`, with a `LLAMASOFT-NOTES.txt`), and our changes to
MAME and Vita3K as patches (`third_party/patches`). Windows, Visual Studio 2026 (18) with its clang, CMake and Ninja,
Git Bash, Python 3 with Pillow for the art tools.

1. `bash tools/get_third_party.sh` - fetches SDL 3.4.16, MAME (libretro) and Vita3K (libretro) at the commits we
   use and applies our patches. Unzip Strawberry Perl Portable 5.42.3.1 (64-bit) to `third_party/strawberry`.
2. `build.bat` - the launcher and the five programs into `build\` (Virtual Jaguar is built into `t2k.exe`). The
   shaders are in `src/shaders` already compiled; to remake them, `python tools/build_shaders.py` (Windows SDK dxc,
   plus the DirectXShaderCompiler release unpacked to `third_party/dxc` for the Vulkan versions).
3. `bash tools/build_mame.sh` (the arcade core, the Tempest driver only),
   `tools\build_vita3k.bat` (TxK's core), `tools\build_t4k_helper.bat` and `tools\build_sg_helper.bat` (the Steam helpers),
   `tools\build_txkpc_helper.bat` (the TxK PC beta's helper). The release also needs the PC beta in `TxK VR Demo\`
   (from Frogacuda's repo: the demo installed there, with his `TxKLauncher.exe`).
4. The launcher's art and sounds are in `art/` already. To remake them: `tools/launcher_art.py` and
   `tools/more_art.py` (from source pictures in `art/`, not in git), `tools/steam_art.py`, `tools/github_art.py`,
   `tools/launcher_sounds.py` (from the games' files).
5. `powershell -ExecutionPolicy Bypass -File tools\package_collection.ps1 -Release -SkipBuild` - the release folder
   and zip in `dist\`.

### Credits and licences

- Tempest (1981): Dave Theurer, Atari. Tempest 2000, Tempest 3000, Space Giraffe, TxK, Tempest 4000: Jeff Minter,
  Llamasoft. All games belong to their respective owners. This project ships none of them; the launcher shows their
  cover art and plays a few of their sounds.
- Tempest 3000's native reconstruction: [Frogacuda](https://github.com/Frogacuda) - see also his
  [OpenMinotaur](https://github.com/Frogacuda/OpenMinotaur).
- Tempest 2000's native port: [Frogacuda](https://github.com/Frogacuda), with jedeyesniv (TEMPEST 2500 too).
- The VLM-1 light synth: Jeff Minter, Llamasoft / Atari (the Jaguar CD's Virtual Light Machine, 1994); run from
  mwenge's free build of its published source ([mwenge/vlm](https://github.com/mwenge/vlm)), which you download.
- Native Tempest 2000 ships Microsoft's redistributable `d3dcompiler_47.dll` (Windows SDK) as `t2k_d3dcompiler.dll`,
  so its shaders compile the same under Proton.
- TxK's 2015 PC beta: found, opened up to the full game and made to run in 2D and VR by
  [Frogacuda](https://github.com/Frogacuda) ([TxK-VR-Demo-OpenXR-and-2D-Mod](https://github.com/Frogacuda/TxK-VR-Demo-OpenXR-and-2D-Mod)),
  who gifted it to the project. The demo itself: Jeff Minter, Llamasoft, 2015.
- [Virtual Jaguar libretro](https://github.com/libretro/virtualjaguar-libretro) (GPL-3.0),
  [MAME](https://github.com/libretro/mame) (GPL-2.0+),
  [Vita3K libretro](https://github.com/WizzardSK/vita3k-libretro) (GPL-2.0),
  [SDL 3](https://libsdl.org) (zlib), [libsndfile](https://libsndfile.github.io/libsndfile/) (LGPL-2.1),
  [miniz](https://github.com/richgel999/miniz) (MIT; TxK PC beta save states).
  Programs containing GPL code (`t2k.exe`, the cores) are distributed under the GPL; the release's `licences` folder
  has every licence text and says where each part's source is.
- Made with [Claude Code](https://claude.com/claude-code).
