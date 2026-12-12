# Space Giraffe: PC OpenXR prototype

The optional Space Giraffe helper now supports stereo rendering and a generic Windows OpenXR presenter.
It is an experimental conversion of the observed Steam PC build 1.104 (February 24, 2009). The initial headset
run works; HUD placement, controller bindings and final gameplay/effects tuning need hands-on evaluation.

## Run

1. Build the OpenXR-enabled helper as described below, close any existing Space Giraffe instance, then run:

   ```powershell
   .\tools\run_space_giraffe_vr.ps1 -GameDirectory 'E:\SteamLibrary\steamapps\common\Space Giraffe'
   ```

2. OpenXR controllers now feed the game's native DirectInput gamepad controls. Keyboard and physical gamepad
   input also remain available. F9 recenters headset position and horizontal facing, including the HUD plane.
   The desktop window shows both eye images. See the controller mapping below.

3. Keep the PowerShell window open until the game exits so the script can restore the original installation
   files. The script backs up the helper and any existing OpenXR loader, temporarily deploys the new files,
   launches through Steam and restores unchanged deployment files after the game closes. Conflicting activation
   files or an already-running game stop deployment. Backups and `sg_helper.log` are saved in the printed run
   folder under `logs/sg-vr/`.

4. For a headset-free stereo preview, add `-Preview`. It uses a simulated 64 mm eye separation and does not
   create an OpenXR instance. `-PreviewYaw 15` and `-PreviewX 0.1` simulate a head turn and lateral movement.
   `-Frames 900` saves `left.bmp`, `right.bmp` and `mirror.bmp` after that many presents and closes the game.
   Omit `-Frames` for normal play.

5. `-Distance 1.0` sets the scene's forward offset in metres (default 1.0 m). `-Scale 0.002` sets metres per original game unit.
   Both defaults need headset evaluation. HUD/text are placed on a stationary plane at the scene's forward
   offset, with a horizontal angular width of about 84 degrees. They move out of view when you turn away.

6. OpenXR eye targets use the runtime's recommended resolution, bounded by runtime and D3D9 limits. Intermediate
   render targets default to four times their original width/height (`512x512` becomes `2048x2048`). Use
   `-RenderScale 1`, `2` or `3` to reduce this cost. This renders geometry into larger buffers; original bitmap
   materials and authored blur/feedback effects retain their source detail. Actual headset sharpness and speed
   still need evaluation.

## Controllers

The bridge uses standard OpenXR actions and suggested core interaction profiles; the active runtime can remap
them. Suggested profiles cover Touch, Index, Vive wands, Windows MR and basic simple controllers. These bindings
are implemented but have not all been tested on hardware. Input is neutral when OpenXR loses focus.

| Native gamepad control | Touch | Index | Vive / Windows MR |
| --- | --- | --- | --- |
| Left stick | Left stick | Left stick | Left trackpad / stick |
| LT / RT (combined DirectInput Z) | Left trigger / right A | Left trigger / right A | Corresponding trigger |
| A / B | Right trigger / right B | Right trigger / right B | Right / left trigger (also drives Z) |
| X / Y | Left X / Y | Left A / B | Unbound |
| LB / RB | Left / right grip | Left / right squeeze | Left / right grip |
| Back | Left stick click | Left stick click | Left trackpad / stick click |
| Start / Pause | Left menu or right stick click | Right stick click | Menu or right trackpad / stick click |

1. Simple controllers provide right Select as A, left Select as X, and right/left Menu as Start/Back; they
   cannot provide analog movement. No reserved system button is intercepted.
2. The right stick controls VR placement: up brings the scene closer, down moves it away, left lowers it and right
   raises it. Movement is proportional to stick deflection, at up to 0.8 m/s after the existing 18% deadzone. The
   stick click keeps its Start/Pause mapping. Right-stick axes are reserved for placement rather than sent to the
   game. Adjustments last for the current session. Distance is bounded to 0.1–20 m; vertical offset to ±5 m.
   On Vive wands, the corresponding right trackpad axes provide the same adjustment.
   Overlay text using the game's UI frustum stays at the launch-time viewing distance when the right stick
   changes playfield distance. It remains head-tracked; scene/effect placement continues to follow the playfield.
3. The game sets five DirectInput axes to `[-1000,1000]`. XR Y axes are inverted to DirectInput's downward-positive
   convention, and triggers share Z (`LT - RT`). Stick input has an 18% deadzone while retaining full travel.
4. With a physical gamepad present, XR buttons are ORed with its buttons and the larger-magnitude input wins
   on each axis. If the native pad temporarily cannot acquire/poll/read while XR is active, XR input still works.
5. When no physical controller enumerates, the helper exposes an in-process DirectInput gamepad with five axes,
   ten buttons and a neutral POV. No virtual-driver installation is required. L3/R3 are currently unbound.
6. Controller connection/profile and activation diagnostics use the `[SG-VR-INPUT]` prefix in `sg_helper.log`.

Bindings follow the [Khronos core input profiles and action conversion rules](https://registry.khronos.org/OpenXR/specs/1.0/html/xrspec.html#semantic-paths-input-profiles).

On Touch/Index, the right trigger provides normal fire and right A provides Superzapper. Right trigger also
acts as native A/confirm in menus; the two inputs are swapped at the OpenXR action bindings.

## Build

1. Use Visual Studio C++ x86 tools and an extracted official Khronos `OpenXR.Loader` NuGet package (tested with
   version 1.1.65):

   ```powershell
   .\tools\build_sg_helper.bat --openxr 'C:\deps\OpenXR.Loader.1.1.65'
   ```

2. Outputs are `build/sg/d3d9.dll` and the **32-bit** `build/sg/openxr_loader.dll`. The runtime must provide a
   compatible 32-bit OpenXR implementation. The helper selects the graphics adapter required by that runtime.
   A runtime offering only 64-bit support would need a separate presenter, which is not implemented.

3. Running `tools/build_sg_helper.bat` without arguments builds the helper without OpenXR dependencies; stereo
   preview and renderer capture are still available. With neither `sg_vr.txt` nor `sg_render_probe.txt` present,
   the helper retains its ordinary startup/window/input behaviour and installs no stereo draw hooks.

## Rendering

1. The captured gameplay uses four world vertex-shader programs that transform position through constants
   `c0` through `c3`. Separate clip-space shaders bypass that transform. One world shader also deforms vertices;
   the original deformation and texture-coordinate logic remain in place.
2. D3DX projection setup is observed at runtime. The projection's depth coefficients identify matching world
   matrices independently of object scale and rotation. World geometry is recovered before projection, converted
   from the game's left-handed coordinates into metres, transformed by the headset/eye pose and reprojected for
   each eye's asymmetric field of view. Negative-Y HUD projections are recognized separately: final on-screen
   HUD draws map the original homogeneous screen positions onto a stationary stereo plane. Off-screen glyph/
   effect texture generation and full-screen image-processing passes keep their original coordinates.
   Render-target provenance follows draws, full clears/fills, copies and uploads. Only samplers declared by
   the active pixel shader count as inputs, so stale texture bindings do not suppress HUD tracking. Image
   composites that already carry tracked content are not transformed a second time.
   Generated render-target textures sampled by non-quad world geometry are treated as materials. Those draws
   sample the original material projection, avoiding eye transforms baked into a texture and applied again by
   the mesh. This is particularly relevant to the playfield grid; its corrected headset depth needs validation.
   Material routing is chosen per draw: a texture reused later by a screen-image pass uses its per-eye copy.
   A permanent material override would leave those later image passes in the original camera coordinates.
   The captured grid-line strips also use the clip-space shader for 98/130-triangle draws. These are CPU-projected
   geometry, rather than full-screen effects: NDC XYZ is unprojected with the active scene frustum, then transformed
   for the current eye. The previous object's stale model matrix is not applied. The original UV/colour shader
   instructions remain intact. `[SG-VR] CPU-projected grid tracking active` confirms this path during gameplay.
   This path also covers individual clip-space effect quads and either observed pass-through shader. Partial
   quads with zero depth use a tracked plane; quads with projected depth retain camera-space depth/parallax.
   Partial passes sampling already-tracked images remain image composites rather than being unprojected a
   second time. In mixed composites, untracked render-texture inputs are anchored individually before sampling;
   a tracked input no longer causes an untracked effect input to bypass placement. Reprojection caches include
   the source revision and conversion mode so same-frame target reuse cannot return an older conversion.
   Screen-space shaders also have tracked position variants. Full-screen image chains feeding scene targets
   are identified across frames; untracked image passes use a stationary plane, while passes carrying tracked
   imagery keep their existing projection. Quad detection covers both user-pointer and vertex-buffer draws.
   Image effects remain flat at that plane. Previous-frame eye textures retain their source eye pose and are
   reprojected when sampled after head movement. Rotational reprojection follows camera rays; translation uses
   a plane at the configured viewing distance because these image histories carry no scene depth. Current-frame
   imagery and mesh-material sampling retain their existing paths. Unchanged poses avoid the extra image pass.
3. Render-target textures, standalone colour surfaces and depth surfaces are duplicated for each eye. Texture
   reads are redirected to the matching eye's histories. Draws, clears, fills, surface copies and texture/surface
   updates are mirrored. The original mono pass is also rendered; game simulation is not executed for each eye.
   Eye viewports, scissor rectangles, clear/copy rectangles and upload regions scale with their actual target.
   Shared depth copies grow to cover every bound colour target. Increasing colour targets alone left off-screen
   rendering black with the game's smaller shared depth surface. Higher-resolution preview captures confirmed
   the effects returned after the depth copies were enlarged.
4. Homogeneous clip coordinates retain game-unit magnitude because a legacy particle shader uses un-divided
   clip Z to calculate point size. Changing only the units produced oversized particles in the first preview.
   At increased render resolutions, the two observed point programs scale their requested size and 40-pixel
   cap together, retaining apparent particle size. Shader variants are created in memory; game files are unchanged.
5. The initial bridge reads completed D3D9 eye images into CPU memory and uploads them to D3D11 OpenXR
   swapchains. This avoids changing the game's D3D9 resource-pool semantics, but it adds synchronization and
   transfer costs. It is not a finished low-latency VR renderer.
6. OpenXR disables desktop vsync in the helper and retains a 60 fps game cap when no explicit cap was configured.
   Headset presentation is not decoupled from the game's render loop. Per-eye feedback is reprojected for head
   movement, with approximate translational depth. Headset comfort, latency, visual scale and effects need
   hands-on review. NUXX, resize/device reset and all gameplay transitions have not been validated.

## Validation and evidence

1. A user-driven 3,600-present gameplay capture completed successfully. It recorded 1,958 sampled draw variants,
   six vertex shaders, twenty pixel shaders and targets at 512x512, 960x1080 and 1920x1080. A separate startup trace
   captured the exact D3DX projection matrices. Captured game programs and data stay under ignored `logs/`.
2. Both the OpenXR-disabled and 32-bit OpenXR-enabled helper builds passed. `sg_stereo_test` passed for projection
   identification, inverse projection/camera recovery, eye disparity, normalized D3D depth and legacy clip units.
   The existing `t2k_stereo` test also passed.
   Further checks cover recognition of the negative-Y HUD projection, HUD head translation and stereo depth.
   A 32-bit `sg_gamepad_test` exercises the real virtual COM device with the standard 272-byte format, signed
   axis ranges, button ordering, optional fields, focus-loss release, physical input merging and enumeration.
3. Desktop-only stereo runs produced different left/right images. A busy preview rendered 83 world transforms in
   its sampled frame; subsequent previews checked corrected clip units and a simulated head turn. The title and
   effects were visually inspected. These checks do not establish final gameplay quality or headset performance.
4. Preview runs exited successfully and restored the installed helper/loader and removed their activation files.
   A live OpenXR launch subsequently initialized through SteamVR and reached the focused headset state.
   Headset image quality, comfort and latency/performance still require the user's review.

## Incompatible implicit API layers

The first live 32-bit launch failed with `XR_ERROR_FILE_ACCESS_ERROR`. Loader diagnostics showed four VIVE layers
registered in the 32-bit OpenXR registry view whose DLLs were actually 64-bit; their loads failed with Windows
error 193. A standalone 32-bit diagnostic succeeded when those layers' manifest-declared opt-out variables were set.

The launch helper now performs a read-only preflight of the 32-bit implicit-layer manifests and PE machine types.
It records opt-outs only for native libraries whose architecture cannot load in an x86 process. The bridge sets
those variables only inside the game process while initializing its OpenXR instance, then restores the previous
values. Registry entries, installed layer files, compatible layers and other VR applications are unchanged.
Errors before instance creation now identify the file-access/runtime-unavailable result symbolically.

This uses the loader's supported `disable_environment` mechanism:
[Khronos API-layer documentation](https://github.com/KhronosGroup/OpenXR-SDK-Source/blob/main/specification/loader/api_layer.adoc).

## Additional rendering captures

`tools/capture_space_giraffe.ps1 -GameDirectory '<installed game directory>'` runs an opt-in passive probe. Start a
level and play normally. Its default 3,600-present capture closes the game and restores the installed helper.
Results include shader programs/disassemblies, projection matrices, constant snapshots and `draws.jsonl`, sampled
every 120 presents with at most 256 distinct variants per sample. Captures also record texture inputs and sampled
vertex positions/bounds. This also works with the OpenXR-enabled build;
it deploys the matching loader without creating an OpenXR instance.

`run_space_giraffe_vr.ps1 -Probe` combines the bounded probe with VR or preview. With `-Frames`, it also saves
original/eye render-target images for diagnosing rendering differences. Probe captures can stall rendering;
disable the probe for normal play and performance evaluation. The launcher restores both activation files on exit.

The game must launch through Steam: direct execution produced application load error `5:0000065434` locally.
Reference: [Khronos OpenXR loader](https://github.com/KhronosGroup/OpenXR-SDK/releases/tag/release-1.1.65),
[Microsoft D3D9 surface-copy API](https://learn.microsoft.com/en-us/windows/win32/api/d3d9/nf-d3d9-idirect3ddevice9-stretchrect).
