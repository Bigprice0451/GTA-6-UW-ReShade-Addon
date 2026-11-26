[CmdletBinding()]
param([Parameter(Mandatory)][int]$ProcessId,[switch]$ExerciseSwitches,[switch]$ExerciseGraphics)
$ErrorActionPreference='Stop'
$game=Get-Process -Id $ProcessId -ErrorAction Stop
$window=$game.MainWindowHandle
if ($window.ToInt64() -eq 0) { throw 'Wait for the VIctory presentation window to open.' }
$modules=@($game.Modules)
if (!($modules | Where-Object ModuleName -ieq 'CoolFoxControls.addon64')) { throw 'The release add-on is not loaded in the selected process.' }
if (!('VictoryWide.Window' -as [type])) {
    Add-Type -Namespace VictoryWide -Name Window -MemberDefinition @'
[DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr GetPropW(IntPtr hwnd,string key);
[DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern bool SetPropW(IntPtr hwnd,string key,IntPtr value);
'@
}
function Read-Mode([string]$Key) { [VictoryWide.Window]::GetPropW($window,"CoolFox.$Key.1").ToInt32() }
function Request-Mode([string]$ModeKey,[string]$RequestKey,[int]$Value,[int]$Expected) {
    if (![VictoryWide.Window]::SetPropW($window,"CoolFox.$RequestKey.1",[IntPtr]$Value)) { throw "Could not send $RequestKey." }
    $timer=[Diagnostics.Stopwatch]::StartNew()
    do {
        if ($game.HasExited) { throw 'Host exited during the check.' }
        if ((Read-Mode $RequestKey) -eq 0 -and (Read-Mode $ModeKey) -eq $Expected) { return }
        Start-Sleep -Milliseconds 70
    } while ($timer.Elapsed.TotalSeconds -lt 15)
    throw "$ModeKey did not acknowledge $Value within 15 seconds."
}
$view=Read-Mode 'CameraMode'
$pad=Read-Mode 'PcPad'
Write-Output "$($game.Path)  PID $ProcessId  camera=$view  input=$pad"
$flags=(Read-Mode Health)-1
if ($flags -ge 0) {
    $mean=(Read-Mode FrameUs)/1000
    $peak=(Read-Mode PeakUs)/1000
    $problems=@()
    $labels=@('input provider missing','camera provider missing','camera request pending','output size mismatch','native camera or HUD mismatch','prompt provider inactive','input layout mismatch')
    for ($i=0;$i -lt $labels.Count;$i++) { if ($flags -band (1 -shl $i)) { $problems+=$labels[$i] } }
    if (!$problems) { $problems=@('no reported faults') }
    Write-Output ('Frame time {0:F1} ms average, {1:F1} ms slowest. {2}.' -f $mean,$peak,($problems -join ', '))
}
$context = Read-Mode 'ActiveContext'
if ($pad -eq 4) { Write-Output "Automatic input context $context (1 menu, 2 on foot, 3 driver, 4 boat, 5 shared vehicle, 0 awaiting readback)." }
if ($ExerciseSwitches) {
    if ((Read-Mode 'AutoInput') -ne 1 -or (Read-Mode 'NativeWide') -ne 1 -or $view -notin 1,2,3,4) { throw 'Exercising both switches requires native camera and automatic-input providers.' }
    if ($pad -notin 0,4 -or (Read-Mode 'ReShadeOpen')) { throw 'Close the ReShade overlay before exercising the switches.' }
    try {
        $modes = @(1,2)
        if ((Read-Mode DisplayModes) -ge 4) { $modes = @(1,3,4,2) }
        foreach ($mode in $modes) {
            Request-Mode CameraMode DisplayRequest $mode $mode
            if ($modes.Count -gt 2) {
                $size = @(@(3440,1440),@(3440,1440),@(2560,1080),@(1920,810))[$mode-1]
                $panelHud = (Read-Mode PanelHud) -eq 1
                $output = if ($panelHud) { @(3440,1440) } else { $size }
                $hudHeight = if ($panelHud) { 1440 } else { $size[1] }
                $clock = [Diagnostics.Stopwatch]::StartNew()
                while ((Read-Mode OutputW) -ne $output[0] -or (Read-Mode OutputH) -ne $output[1] -or (Read-Mode SceneW) -ne $size[0] -or (Read-Mode SceneH) -ne $size[1] -or (Read-Mode HudW) -ne [int]($hudHeight*16/9) -or (Read-Mode HudH) -ne $hudHeight) {
                    if ($game.HasExited -or $clock.Elapsed.TotalSeconds -ge 10) { throw "Presentation did not reach $($size -join 'x')." }
                    Start-Sleep -Milliseconds 80
                }
                Write-Output "Mode $mode. Scene $((Read-Mode SceneW))x$((Read-Mode SceneH)), HUD $((Read-Mode HudW))x$((Read-Mode HudH)), output $($output -join 'x')."
            }
            if ((Read-Mode PcPad) -ne $pad) { throw 'Camera change also changed input.' }
        }
        foreach ($mode in 0,4) {
            $request = if ($mode -eq 0) { 1 } else { 2 }
            Request-Mode PcPad LayoutRequest $request $mode
            if ((Read-Mode CameraMode) -ne 2) { throw 'Input change also changed the camera mode.' }
        }
    } finally {
        try { Request-Mode CameraMode DisplayRequest $view $view }
        finally { $restore = if ($pad -eq 0) { 1 } else { 2 }; Request-Mode PcPad LayoutRequest $restore $pad }
    }
    Write-Output 'The host acknowledged the supported display modes and stock and automatic PC input independently. Original modes restored.'
}


if (Read-Mode 'NativePrompts') {
    Write-Output "Native icon provider loaded. Shared movie drawn=$((Read-Mode 'PromptMovie') -eq 1)."
}
if ($ExerciseGraphics) {
    $previous=Read-Mode 'AppliedQuality'
    if ($previous -notin 1,2,3) { throw 'Select a graphics preset first so it can be restored after this test.' }
    try {
        foreach ($profile in 1,2,3) {
            Request-Mode AppliedQuality QualityRequest $profile $profile
            $bvh=(Read-Mode RendererBvh)-1
            if ((Read-Mode QualityStatus) -ne 2 -or $bvh -ne @(0,2,3)[$profile-1]) { throw "Title or renderer differs for preset $profile." }
            if ((Read-Mode CameraMode) -ne $view -or (Read-Mode PcPad) -ne $pad) { throw 'Graphics switch affected camera or input mode.' }
            Write-Output "Live preset $profile confirmed. Renderer BVH quality $bvh."
        }
    } finally { Request-Mode AppliedQuality QualityRequest $previous $previous }
}