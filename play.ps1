param([switch]$TestInput, [int]$AudioCaptureSeconds = 0, [switch]$FrameTrace,
      [switch]$InputDiagnostics, [switch]$GpuRaster, [switch]$GpuPresent, [switch]$NativeGraphics, [switch]$SoftwareRaster, [switch]$CaptureFrames,
      [string]$CapturePrefix = 'logs/flicker/frame', [switch]$Fullscreen,
      [ValidateRange(0,4)][int]$RenderScale = 0, [switch]$StandardAspect,
      [int]$WatchdogSeconds = 0, [switch]$Settings,
      [ValidateRange(640,7680)][int]$WindowWidth = 960,
      [ValidateRange(480,4320)][int]$WindowHeight = 540,
      [switch]$VSync, [ValidateRange(0,100)][int]$MasterVolume = 100,
      [switch]$MuteInBackground, [ValidateRange(0,1000)][int]$FrameRateLimit = 0,
      [switch]$PspTraining)
$ErrorActionPreference = 'Stop'
$exe = Join-Path $PSScriptRoot 'build/RelWithDebInfo/crash_tag_team_racing.exe'
if (-not (Test-Path -LiteralPath $exe)) { throw 'Run build.ps1 first' }
if ($PspTraining) {
    $packRoot = if ($env:CTTR_CONTENT_DIR) { $env:CTTR_CONTENT_DIR } else { Join-Path $PSScriptRoot 'content' }
    if (-not (Test-Path -LiteralPath (Join-Path $packRoot 'installed.txt'))) { throw 'Run import-content.ps1 before launching PSP training.' }
}
if ($Settings) {
    $editor = Start-Process -FilePath $exe -ArgumentList '--settings' -PassThru -WindowStyle Normal
    $editor.WaitForExit()
    exit $editor.ExitCode
}
$required = @('USB', 'AC97_READY', 'PB_EXEC', 'TITLE_KEVENTS',
              'NV2A_IRQ', 'FB_WINDOW', 'AUDIO_HOST')
foreach ($name in $required) { Set-Item -Path "Env:RECOMP_$name" -Value '1' }
$env:RECOMP_VBLANK = 'paced'
# Single-CPU model: the console never ran two guest threads at once, and
# titles lean on that. Without the lock their recompiled threads race on
# host cores and a replayed session diverges in the game's own per-frame
# sampling (the merged-mode aim is the loudest example). With the lock a
# guest thread holds the CPU while it runs guest code and yields for the
# length of every kernel call -- the points where the console's scheduler
# would switch threads anyway.
$env:RECOMP_GUEST_LOCK = '1'
$quiet = @('PB_WALK', 'NV2A_TRACE', 'PB_SCAN', 'PB_EXEC_VERBOSE', 'JMP_DIAG',
           'WAIT_DIAG', 'TRACE_ARGS', 'TRACE_DEREF', 'KEY_TRACE', 'INPUT_DIAG', 'INPUT_DIAGNOSTICS',
           'APU_RING', 'AUDIO_ZERO_DIAG', 'AUDIO_WAV', 'AUDIO_WAV_SECS',
           'FRAME_TRACE', 'FRAME_TRACE_METHODS', 'FB_DUMP', 'FB_DUMP_FLIPS',
           'TEX_DUMP', 'TEX_DUMP_EVERY', 'PAD_LIVE', 'USB_STATS', 'GPU_RASTER', 'FB_CAPTURE',
           'GPU_CULL', 'GPU_DEPTH_RESIDENT', 'GPU_PRESENT', 'GPU_DEFER_FENCES')
foreach ($name in $quiet) { Remove-Item -Path "Env:RECOMP_$name" -ErrorAction SilentlyContinue }
# Explicit zeroes override the executable's native defaults for diagnostic modes.
$env:RECOMP_GPU_RASTER = '0'; $env:RECOMP_GPU_PRESENT = '0'; $env:RECOMP_GPU_DEFER_FENCES = '0'
if (-not ($SoftwareRaster -or $GpuRaster -or $GpuPresent)) { $NativeGraphics = $true }
$env:RECOMP_PB_WALK = 'dma'
$env:RECOMP_HEAP_RECLAIM = '1'
$env:RECOMP_WATCHDOG_SECS = '0'
if ($WatchdogSeconds -gt 0) { $env:RECOMP_WATCHDOG_SECS = [string]$WatchdogSeconds }
$env:RECOMP_TRACE_BUDGET = '0'
$env:RECOMP_KERNEL_LOG_BUDGET = '0'
# Only explicit flags override the saved PC settings.
$savedTestStage = $env:CTTR_TEST_STAGE
$savedTestPlayers = $env:CTTR_TEST_PLAYERS
$savedGameSaveRoot = $env:RECOMP_SAVE_DIR
$savedOverrides = @{}
foreach ($name in @('WIDESCREEN', 'RENDER_SCALE', 'FULLSCREEN', 'WINDOW_WIDTH',
                    'WINDOW_HEIGHT', 'VSYNC', 'MASTER_VOLUME', 'MUTE_BACKGROUND', 'FRAME_RATE_LIMIT')) {
    $savedOverrides[$name] = [Environment]::GetEnvironmentVariable("RECOMP_$name", 'Process')
}
try {
if ($PspTraining) {
    $env:CTTR_TEST_STAGE = 'onfoot_tutorial'; $env:CTTR_TEST_PLAYERS = '1'
    $env:RECOMP_SAVE_DIR = Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'CTTR\PSPTraining'
}
if ($PSBoundParameters.ContainsKey('StandardAspect')) { $env:RECOMP_WIDESCREEN = if ($StandardAspect) { '0' } else { '1' } }
if ($PSBoundParameters.ContainsKey('RenderScale')) { $env:RECOMP_RENDER_SCALE = [string]$RenderScale }
if ($PSBoundParameters.ContainsKey('Fullscreen')) { $env:RECOMP_FULLSCREEN = if ($Fullscreen) { '1' } else { '0' } }
if ($PSBoundParameters.ContainsKey('WindowWidth')) { $env:RECOMP_WINDOW_WIDTH = [string]$WindowWidth }
if ($PSBoundParameters.ContainsKey('WindowHeight')) { $env:RECOMP_WINDOW_HEIGHT = [string]$WindowHeight }
if ($PSBoundParameters.ContainsKey('VSync')) { $env:RECOMP_VSYNC = if ($VSync) { '1' } else { '0' } }
if ($PSBoundParameters.ContainsKey('FrameRateLimit')) { $env:RECOMP_FRAME_RATE_LIMIT = [string]$FrameRateLimit }
if ($PSBoundParameters.ContainsKey('MasterVolume')) { $env:RECOMP_MASTER_VOLUME = [string]$MasterVolume }
if ($PSBoundParameters.ContainsKey('MuteInBackground')) { $env:RECOMP_MUTE_BACKGROUND = if ($MuteInBackground) { '1' } else { '0' } }
$env:RECOMP_AUDIO_BUF_SAMPLES = '2048'
$env:RECOMP_AUDIO_BUF_COUNT = '6'
New-Item -ItemType Directory -Path (Join-Path $PSScriptRoot 'logs') -Force | Out-Null
if ($TestInput) {
    $env:RECOMP_PAD_LIVE = 'logs/pad-live.txt'
    Set-Content -LiteralPath (Join-Path $PSScriptRoot $env:RECOMP_PAD_LIVE) -Value ''
}
if ($AudioCaptureSeconds -gt 0) {
    $env:RECOMP_AUDIO_WAV = 'logs/intro-audio.wav'
    $env:RECOMP_AUDIO_WAV_SECS = [string]$AudioCaptureSeconds
}
if ($FrameTrace) {
    $env:RECOMP_FRAME_TRACE = 'logs/frame-trace.flag'
}
if ($InputDiagnostics) {
    $env:RECOMP_INPUT_DIAG = '1'
    $env:RECOMP_INPUT_DIAGNOSTICS = '1'
    $env:RECOMP_KEY_TRACE = '1'
    $env:RECOMP_USB_STATS = '1'
}
if ($GpuRaster) { $env:RECOMP_GPU_RASTER = '1' }
if ($GpuPresent) { $env:RECOMP_GPU_RASTER = '1'; $env:RECOMP_GPU_PRESENT = '1' }
if ($NativeGraphics) {
    $env:RECOMP_GPU_RASTER = '1'; $env:RECOMP_GPU_PRESENT = '1'; $env:RECOMP_GPU_DEFER_FENCES = '1'
}
if ($CaptureFrames) {
    New-Item -ItemType Directory -Path (Split-Path (Join-Path $PSScriptRoot $CapturePrefix)) -Force | Out-Null
    $env:RECOMP_FB_CAPTURE = $CapturePrefix
    Remove-Item -LiteralPath (Join-Path $PSScriptRoot "$CapturePrefix.flag") -ErrorAction SilentlyContinue
}
$process = Start-Process -FilePath $exe -WorkingDirectory $PSScriptRoot -PassThru -WindowStyle Normal `
    -RedirectStandardOutput (Join-Path $PSScriptRoot 'logs/boot.stdout.log') `
    -RedirectStandardError (Join-Path $PSScriptRoot 'logs/boot.stderr.log')
$null = $process.Handle
$process.WaitForExit()
$process.Refresh()
Write-Output "Game exit code: $($process.ExitCode); see logs/boot.*.log"
exit $process.ExitCode
} finally {
    [Environment]::SetEnvironmentVariable('CTTR_TEST_STAGE', $savedTestStage, 'Process')
    [Environment]::SetEnvironmentVariable('CTTR_TEST_PLAYERS', $savedTestPlayers, 'Process')
    [Environment]::SetEnvironmentVariable('RECOMP_SAVE_DIR', $savedGameSaveRoot, 'Process')
    foreach ($name in $savedOverrides.Keys) {
        [Environment]::SetEnvironmentVariable("RECOMP_$name", $savedOverrides[$name], 'Process')
    }
}

