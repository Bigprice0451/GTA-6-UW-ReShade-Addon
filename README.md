# GTA 6 UW ReShade Mod Addon for ReShade 6.8.0

GTA 6 UW ReShade Mod Addon is a Windows x64 ReShade add-on. Install it once per rendering host. Keep using that host's usual Steam entry, command or launcher.

Download the **x64 add-on archive** from the [v1.4.0 release](https://github.com/Bigprice0451/GTA-6-UW-ReShade-Addon/releases/tag/v1.4.0). The same release includes a developer kit for adapting other VIctory forks. The native controls, prompts and graphics presets require a host built with the adapter. See the [fork build and verification guide](README-Adapter.md).

## Install

1. Close the host. In the archive, copy **CoolFoxControls.addon64** into the folder containing the host's ReShade **dxgi.dll**. For VIctory this is normally the folder containing the Windows renderer executable. A custom ReShade Add-on search path takes precedence.
2. For a fresh x64 D3D12 installation, copy **Optional-Runtime/dxgi.dll** beside the Windows host executable. This is ReShade 6.8.0 with full add-on support. An installation already using that runtime can keep its existing proxy and presets. If a different proxy owns dxgi.dll, resolve that host's proxy setup before installing.
3. Launch the host normally. Press **Home** and select **GTA 6 UW ReShade Mod Addon**. Existing Cool Fox display, input and telemetry preferences carry over. For a new profile, PC controls and compact telemetry default to enabled when supported.

The main archive contains zero ReShade effects. When upgrading from 1.3.0 on a native-prompt host, remove **CoolFoxPcPrompts.fx** from the active effect search path. Use **Reload** on ReShade Home or launch the game again to refresh its list.

The panel follows your ReShade theme. Open **Camera and HUD** to choose the scene resolution. Select **3440 × 1440**, **2560 × 1080**, or **1920 × 810** under **Camera and HUD**. The 3D scene resizes live. The 16:9 HUD stays at 2560 × 1440 inside the 3440 × 1440 output, so reducing scene resolution keeps menus and prompts sharp. Uncheck the active lower resolution to return to 3440 × 1440. Uncheck 3440 × 1440 for the standard camera. **Live diagnostics** shows the internal render size after the title applies its own render scale. Older adapters retain their supported camera choices.

**Window** selects borderless or DXGI exclusive fullscreen. Borderless is the installation default. **Keep game focused** confines and hides the Windows pointer while the game has focus and keeps its window above the taskbar. Open ReShade or switch apps to release the pointer. The panel reports the applied window mode. Windows may decline exclusive mode when the game is in the background.

**Memory** depends on the renderer as well as the selected size. Lower modes allocate smaller scene buffers. The HUD and output keep their full resolution. VIctory can retain GPU memory after a live change. Heavy scenes can pause briefly while the title rebuilds its targets. A prerecorded clip or loading illustration keeps the aspect ratio of its original artwork.

**Key bindings** shows the active controls. If a check fails, **Show all issues** lists the current warnings.

## What the host supplies

Frame timing and output size work through the ReShade runtime. A host can supply the v1 camera interface, the automatic input interface, both, or neither. GTA 6 UW ReShade Mod Addon detects each on the runtime window, including when a provider starts late. Repository URLs, install paths and Windows host executable names play no role in detection.

**Ultrawide camera** uses the host's native camera and compositor for GTA VI Xbox 1.0.2.1. Choose the host's **Series X** profile and a 3440 x 1440 desktop. The current source adapter automatically detects an add-on and dxgi.dll beside the renderer. Older bridged builds or custom ReShade search paths can use COOLFOX_NATIVE_DISPLAY=3440x1440 and VICTORY_DISPLAY_MODE=3440x1440 in their normal launch environment. Launch the renderer with a visible game window. A fork using a separate fallback presentation window can report telemetry only. The live switch changes the native camera aspect between 1.7778 and 2.3889 while preserving a centered, undistorted HUD.

**Keyboard and mouse** is one checkbox for the whole game. The host reads the title's active actions and selects menu, walking, driver or boat controls. Open **Key bindings** to see the current keys. On foot, WASD moves, Shift sprints, Space jumps and R reloads. In the driver seat, W/S accelerates and brakes. In a boat, either Shift key opens the throttle, either Ctrl key brakes and A/D steer. RMB aims and LMB fires. English player selection uses Enter, Space and F for A, X and Y. On the current host adapter, the title’s shared button library draws the physical key for each of its 38 symbols in menu, walking, driving, boat and shared-vehicle contexts. The 1.4 adapter draws vector keycaps, arrows and mouse buttons traced from the RDR2 PC manual. Key combinations follow the active GTA VI bindings. Turning PC controls off restores the controller art, including on a menu that is already open. Older automatic-input hosts without the native prompt provider can optionally copy **Mods/CoolFoxPcPrompts.fx** from the developer kit into a ReShade effect search path for English player-selection prompts. A baked image, video or literal controller label has no shared symbol for the adapter to replace.

**Graphics quality** defaults to Series S on a new installation. Series X and PS5 Pro settings are also available. Your saved choice overrides the default. Open **Graphics quality → Live preset** while playing. The host applies 39 graphics, AI, population and physics fields, compares the values in the title and checks the renderer’s BVH quality. The Xbox boot identity, output size and HUD are independent. The PS5 Pro selection requests high RT directional/local shadows and Ultra BVH. The panel reports whether the host can compile the complete ray-tracing builder. A missing stage limits actual RT rendering. The saved preset is applied once the title settings are ready on the next launch.

Graphics, camera, PC input and compact telemetry preferences are saved in the host's ReShade configuration. The host detects the control context again when a session begins. Forks with the older manual input provider need the current developer kit for automatic input.

**Live diagnostics** shows frame timing, output dimensions, applied camera mode, input and shader status. The compact overlay can be turned off here. Native camera/HUD readback is available when the host exposes the recognized title image. A telemetry-only status means that the camera and input providers are absent. Fork maintainers can use the separate developer kit to port the interfaces.

For troubleshooting, check the Add-ons tab for **GTA 6 UW ReShade Mod Addon** and check **Live diagnostics → Title prompts** for native prompt status. To uninstall, close the host and remove the .addon64 and any separately installed legacy .fx. Keep a shared ReShade runtime, presets and other mods in place. No game binaries or save files are part of the install.

