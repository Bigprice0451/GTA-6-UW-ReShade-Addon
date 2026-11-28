# VIctory-NVIDIA host for GTA 6 UW ReShade Mod Addon 1.6.0

This Windows x64 renderer contains the mouse weapon-wheel implementation for the GTA VI Xbox 1.0.2.1 layout. It is built from VIctory-NVIDIA v2026.11.28.03 with the 1.6.0 NVIDIA patch in the mod's Developer Kit. Use it with an existing working VIctory-NVIDIA setup and its normal runtime dependencies.

1. Close the game. Extract this archive to its own folder. Install the 1.6.0 add-on beside this copy of `victory.exe`. If needed, install the optional ReShade 6.8.0 x64 full add-on runtime there as `dxgi.dll`.
2. Point your VIctory launcher at this renderer. Carry over your existing paths for game data, saves, cache and NVIDIA Streamline. A launcher which reinstalls its own renderer on startup must select this build as its source.
3. Use the included `scripts/play-foxhound.ps1` with `-SharedMenu` for the combined F1 and Home panel. If your launcher already passes that switch, keep its other launch options. For an existing 3440 × 1440 setup, the following PowerShell example assumes your game and Streamline paths are already configured. Run it from the extracted host directory.

```powershell
$env:COOLFOX_NATIVE_DISPLAY = '3440x1440'
.\scripts\play-foxhound.ps1 -Exe (Join-Path $env:VICTORY_GAME_DIR 'game_scarlett_master.exe') -Runner (Resolve-Path .\victory.exe).Path -SharedMenu -Fps 30 -Dlss quality -FrameGen -Res 4k -More @{VICTORY_DISPLAY_MODE='3440x1440'; VICTORY_NATIVE_1440P='0'; VICTORY_RENDER_1080P='0'}
```

The example selects the Series X boot configuration. Use the ReShade Display tab to select the scene resolution and graphics preset. Open Controls and enable keyboard and mouse. Hold Tab, point at a card and left-click to equip. Q switches between Weapons and Items.

For Steam with RTSS, use borderless fullscreen. If you need to revert, select your previous renderer and its matching add-on in your launcher.

Source and license are available in the [1.6.0 release](https://github.com/Bigprice0451/GTA-6-UW-ReShade-Addon/releases/tag/v1.6.0) and the [upstream source tree](https://github.com/trustno1-coder/VIctory-NVIDIA/tree/f4608f0c5d139e0da4f9a47ecfd4be833d264a39).
