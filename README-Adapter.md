# GTA 6 UW ReShade Mod Addon developer kit

The main mod archive installs directly into ReShade. This kit contains the add-on source and an optional VIctory source adapter. It requires no mod launcher.

## NVIDIA adapter in 1.6.0

The default patch targets VIctory-NVIDIA v2026.11.28.03, commit f4608f0c5d139e0da4f9a47ecfd4be833d264a39. In the patched checkout, see `docs/managed-reshade-player.md` for the menu, input, fullscreen, DLSS and build details. The wheel uses client-height-scaled card rectangles in `gameinput/pc_controls/pointer.rs`. Ten input tests passed, including resolution scaling, the tutorial menu bank and click timing. Equipping an item with this revision has not been verified in the game.

The original 1.4 adapter remains available with `-PortDir .\Porting` for earlier forks. The 1.6 wheel needs the NVIDIA adapter or a port of it.

## Build a fork

Run the following in PowerShell from this kit. Use a trusted local checkout or an HTTPS Git URL.

~~~powershell
.\Build-Fork.ps1 -Repo 'E:\src\my-victory' -CheckOnly
.\Build-Fork.ps1 -Repo 'E:\src\my-victory'
.\Build-Fork.ps1 -Repo 'https://github.com/trustno1-coder/VIctory-NVIDIA.git' -Revision 'v2026.11.28.03'
~~~

The helper uses Git, the fork's Rust toolchain, MSVC and the Windows SDK. It works in a separate checkout, applies Porting-NVIDIA/victory-wide.patch and prints the resulting host path. Select that build through your fork's normal launch workflow. Install the runtime mod beside that host and select Series X. Your machine's Steam and save configuration belong to the host.

The build cache includes the selected commit and patch digest. An incompatible renderer can need a manual port. Each adapter directory has a victory-wide.patch and base/ with the original Git blobs. Use -PortDir to select an alternate adapter. A clean source check verifies patch application. After running the title, Test-RunningFork.ps1 -ProcessId <PID> -ExerciseSwitches checks the live bridge and restores the original modes.

## Runtime contract

The add-on reads properties on ReShade's effect-runtime HWND. A camera provider advertises CoolFox.NativeWide.1 and CoolFox.CameraMode.1. Handle the registered CoolFox.CameraAspect.1 window message with WPARAM 1 for standard or 2 for wide, then publish the actual applied mode. The renderer owns projection, scene size, cinematic matte and the separate HUD composite. Initialize these for the recognized title before creating display buffers.

The 1.4 adapter adds modes 3 (2560 × 1080) and 4 (1920 × 810). Publish the highest supported mode in `CoolFox.DisplayModes.1`. The resolution table in `lifecycle.rs` specifies the scene size, separate 16:9 HUD and tiled display pool. `graphics_profiles.rs` commits the title settings, rebuilds its display planes through the stock single-plane transition and requests the native frame-boundary graphics refresh. That last step also resets Scaleform viewports. `host.rs` reports the D3D12 texture dimensions as `CoolFox.SceneW.1`, `SceneH`, `HudW`, `HudH`, `OutputW` and `OutputH` under the same naming convention. The add-on reads its internal-render telemetry only on the recognized title image.

The window-mode provider advertises `CoolFox.WindowModes.1`. A `WindowWanted` value of 1 selects borderless and 2 requests exclusive. The rendering thread pauses presentation for the change, then the window thread calls DXGI. The renderer resizes the swap-chain buffers before resuming. `WindowApplied` holds the DXGI readback (1 borderless, 2 exclusive, 3 declined). The focus checkbox sets `FocusWanted` only while the overlay is closed. The window thread owns clipping, cursor visibility and the temporary topmost style. It releases them on deactivation or teardown. All these properties use the `CoolFox.<name>.1` form. If a fork lacks these capabilities its options stay disabled.

In `ReShade.ini`, the `[CoolFoxDisplay]` section stores `ResolutionHeight` (1440, 1080 or 810), `Ultrawide`, `ExclusiveFullscreen`, `KeepFocused` and `GraphicsProfile` (1 Series S by default, 2 Series X, 3 PS5 Pro). Existing preferences take priority. The separate boot console remains Series X for this title's native ultrawide adapter. To verify a port, exercise the three resolutions and compare the printed texture sizes as well as the camera, then reopen the game and verify the saved resolution.

The automatic input provider advertises CoolFox.AutoInput.1 only for the recognized title. CoolFox.PcPad.1 accepts 4 for automatic, 3 for suspended and zero for stock. Old add-ons can still request their historical modes 1 and 2. The host publishes CoolFox.ActiveContext.1 as 1 for menus, 2 for on foot, 3 for a driver, 4 for a boat and 5 when both actions are enabled. In that shared context both accelerator and brake key pairs work. A zero means that readback is pending. The add-on displays the current context. It saves the PC input checkbox, camera choice and pinned telemetry through the ReShade configuration API.

## PC input reference

The Rust implementation is in crates/victory-hle/src/modules/gameinput/pc_controls.rs in the source adapter. It looks up the title's action descriptors and uses the same bank match and enabled bit as the title. The input table is version-specific. The launcher fingerprints the original title before enabling the provider. Each sampled record must carry its expected action hash. A missing or mismatched record falls back to menu-safe buttons. The add-on posts the registered CoolFox.InputReader.1 message to its own presentation window. The host samples that window at most once per 32 milliseconds and accepts physical keys only while focused.

On this build the frontend LT/RT action records identify controller source codes 0x3009/0x300C. INPUT_VEH_BOAT_ACCELERATE and INPUT_VEH_ACCELERATE both carry 0x300C. Boat aim carries the LB code and boat fire carries RB. The boat layout routes Shift to RT and Ctrl to LT. The driver layout routes W/S to those triggers. The on-foot mapping uses the title's own registered controls for sprint (left stick click), jump (A), reload (X), cover (RB) and crouch (B). The correct physical button can differ between GTA V, RDR2 and GTA VI even for the same action. Menu Space sends X in both the provider and the English player-selection shader.

The PC key comparison used RDR2 1.0.1491.50 and GTA V Enhanced 1.0.1158.16. RDR2's local KeyMappings contained an empty CustomMappings/Actions element. GTA V Enhanced's binary profile was not decoded. GTA V supplied the driver keys and RDR2 supplies a reference for Shift boat throttle. Dedicated passenger controls, scroll-wheel weapon selection and prompts baked into artwork or videos are unverified or incomplete.

References include the [Rockstar RDR2 PC manual](https://media-rockstargames-com.akamaized.net/rockstargames-newsite/img/manuals/en_us/RDR2-PC-MANUAL-EN.pdf), [RDR2 input research](https://github.com/femga/rdr3_discoveries/blob/master/Controls/README.md) and [Cfx GTA V controls](https://docs.fivem.net/docs/game-references/controls/).

## Native button icons and graphics presets

For custom add-on directories set VICTORY_GTA6_ADDON=1 before starting the host. The default layout is discovered next to the renderer. The native provider advertises CoolFox.NativePrompts.1. The shader fallback switches off on that host. CoolFox.PcKeysEnabled.1 holds the saved checkbox while overlay input is suspended. CoolFox.PromptMovie.1 means that the title loaded the supported movie and called a registered Boolean method. The GamePad methods expose the current context in three bits. Each button sprite refreshes its art on a context change. The title owns the layout, language, visibility and placement of each prompt. The provider changes the icon face inside that layout.

The handler in crates/victory-hle/src/modules/title_prompts.rs accepts only the exact original library and validates the reconstructed bytes before publishing them. To rebuild after editing the key captions, run the following from crates/victory-hle/src/modules/title_prompts. The script reads the supported title archive, builds the replacement ActionScript with JPEXS 26.4.0 and emits icons.delta. The fork build embeds that delta. Keep generate_keys.py in sync with gameinput/pc_controls.rs. The file rdr2-glyphs.json contains normalized vector contours of functional key and mouse symbols. To regenerate those contours, run the following in the same directory with the English RDR2 PC manual linked above. K and numpad 2 are companion shapes. Groups reuse the individual keys. The 38 sprites redraw only when input context changes.

~~~powershell
python -m pip install PyMuPDF Pillow numpy opencv-python
python trace_rdr2.py RDR2-PC-MANUAL-EN.pdf rdr2-glyphs.json
~~~

A host publishing CoolFox.PanelHud.1 keeps a 2560 × 1440 HUD and 3440 × 1440 output in all three scene modes. The scene and HUD use two tiled RGBA8 surfaces each. Count 128 × 128 tiles per surface and round the combined bytes up to a whole MiB for the guest. The three reservations are 71, 53 and 44 MiB.

~~~powershell
python build_icons.py "E:\game\data.rpf" "E:\tools\ffdec.jar" --java "E:\jdk\bin\java.exe"
~~~

The host advertises CoolFox.GraphicsProfiles.1. The registered CoolFox.GraphicsProfile.1 message accepts 1 (Series S), 2 (Series X) and 3 (PS5 Pro settings). The window thread owns each transaction. graphics_profiles.rs constructs a native settings container, copies the active settings with the title's assignment routine, edits the listed fields, invokes its commit routine and destroys the temporary. Before the game allocates its heaps, prepare_heaps moves 448 MiB from the unused X reserve to Game Physical (128 MiB for the S boot budget). The combined size stays constant. The native shadow factory also reserves the optional RT tile targets at construction, so a later shadow pass can bind them after a live switch. This addresses the title allocator exhausting its original 2199 MiB X heap while streaming the opening scene on Pro settings. The two Xbox columns come from separately booted S and X settings collections. The Pro column applies the supplied graphics specification to the X settings. The table includes floats and one-byte booleans. It excludes video dimensions and save preferences.

CoolFox.QualityStatus.1 is 1 while waiting for the title, 2 after matching all fields and the renderer BVH readback, and 3 on a mismatch. CoolFox.AppliedQuality.1 carries the confirmed preset. CoolFox.RendererBvh.1 stores quality plus one so zero can mean unavailable. A zero-argument message rechecks all 39 active fields and the renderer without committing settings, and refreshes CoolFox.RtStatus.1 (1 inactive, 2 waiting, 3 translation incomplete, 4 compiled). On a Pro request, the existing GPU worker pool compiles pending builder stages in the background. The host enables the group together at a frame boundary. The GPU adapter gates optional RT passes on the existing complete-builder check and preserves its per-frame binding safeguards. Compiled pipelines alone do not prove correct lighting. Console identity and boot memory budgets cannot be switched by these presets.

## Build and verify the add-on

From Mods, clone https://github.com/crosire/reshade at tag v6.8.0 into reshade-sdk and initialize its deps/imgui submodule. Build.cmd produces CoolFoxControls.addon64 with VS 2022 Build Tools. The .fx file is compiled by ReShade at runtime. In an x64 MSVC tools prompt, compile VerifyControls.cpp with the following command.

~~~cmd
cl /nologo /EHsc /std:c++17 /Ireshade-sdk\include VerifyControls.cpp user32.lib d3d12.lib dxgi.lib
~~~

Run VerifyControls.exe from a test directory containing the rebuilt add-on and ReShade64.dll from the full add-on runtime. Create a ReShade.ini containing [GENERAL] in the test directory before loading the runtime by that name. This test creates a hidden WARP D3D12 window and exercises generic telemetry, partial providers and input suspension. Put an empty [GENERAL] section in ReShade.ini for an explicit runtime test. Run VerifyControls.exe --save 0 then VerifyControls.exe --verify 0 as separate processes, and repeat with 1 to check persistence. From the host checkout run cargo test --locked -p victory-hle --target x86_64-pc-windows-msvc --lib pc_controls::tests for the boat, driver, on-foot and menu mapping tests. For an actual port also test the camera against the same 3D shot, inspect the HUD and menu, check the automatic walking, driver and boat transitions and check prompt rendering after restarting.

To package, put the official x64 full-add-on DLL at Mods/ReShade64.dll. From the kit root run python package-addon.py --mods Mods --out Releases. Python 3 and 7-Zip are required. To regenerate the bundled adapter against a Cool Fox baseline with the bridge changes in the working tree, pass --bridge-repo with that checkout. Keep published archives and the matching source kit together.

