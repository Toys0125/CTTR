param([int]$Seconds = 30, [int]$WatchdogSeconds = 10)
$ErrorActionPreference = 'Stop'
if ($Seconds -lt 1) { throw 'Seconds must be positive' }
$exe = Join-Path $PSScriptRoot 'build/RelWithDebInfo/crash_tag_team_racing.exe'
if (-not (Test-Path -LiteralPath $exe)) { throw 'Run build.ps1 first' }
$env:RECOMP_WATCHDOG_SECS = [string]$WatchdogSeconds
$env:RECOMP_KEYBOARD = '1'
$env:RECOMP_USB = '1'
$env:RECOMP_AC97_READY = '1'
$env:RECOMP_PB_EXEC = '1'
Remove-Item Env:RECOMP_PB_WALK -ErrorAction SilentlyContinue
$env:RECOMP_TITLE_KEVENTS = '1'
$env:RECOMP_VBLANK = '1'
$env:RECOMP_NV2A_IRQ = '1'
$env:RECOMP_FB_WINDOW = '1'
$env:RECOMP_JMP_DIAG = '1'
$env:RECOMP_WAIT_DIAG = '1'
$env:RECOMP_TRACE_ARGS = '8'
$env:RECOMP_TRACE_DEREF = '1'
$env:RECOMP_TRACE_BUDGET = '100'
$env:RECOMP_KEY_TRACE = '1'
$env:RECOMP_INPUT_DIAG = '1'
$env:RECOMP_AUDIO_HOST = '1'
$env:RECOMP_APU_RING = '1'
$env:RECOMP_AUDIO_ZERO_DIAG = '1'
$env:RECOMP_AUDIO_WAV = 'logs/intro-audio.wav'
$env:RECOMP_AUDIO_WAV_SECS = '60'
$env:RECOMP_AUDIO_BUF_SAMPLES = '2048'
$env:RECOMP_AUDIO_BUF_COUNT = '6'
$env:RECOMP_PAD_LIVE = 'logs/pad-live.txt'
$env:RECOMP_FRAME_TRACE = 'logs/frame-trace.flag'
$env:RECOMP_FB_DUMP = 'logs/frame-'
$env:RECOMP_FB_DUMP_FLIPS = 'logs/capture.flag'
$env:RECOMP_TEX_DUMP = 'logs/movie-tex-'
$env:RECOMP_TEX_DUMP_EVERY = '30'
New-Item -ItemType Directory -Path (Join-Path $PSScriptRoot 'logs') -Force | Out-Null
Set-Content -LiteralPath (Join-Path $PSScriptRoot 'logs/pad-live.txt') -Value ''
$process = Start-Process -FilePath $exe -WorkingDirectory $PSScriptRoot -PassThru `
    -RedirectStandardOutput (Join-Path $PSScriptRoot 'logs/boot.stdout.log') `
    -RedirectStandardError (Join-Path $PSScriptRoot 'logs/boot.stderr.log')
# Retain the handle before a fast exit so Windows PowerShell keeps ExitCode.
$null = $process.Handle
if (-not $process.WaitForExit($Seconds * 1000)) {
    $process.Kill()
    $process.WaitForExit()
    Write-Output "Stopped diagnostic boot after $Seconds seconds; see logs/boot.*.log"
} else {
    $process.Refresh()
    Write-Output "Game exit code: $($process.ExitCode); see logs/boot.*.log"
}
