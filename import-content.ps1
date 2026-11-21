param(
    [string]$PspIso = 'Z:\Downloads\CrashTagTeamRacingUSA\Crash Tag Team Racing (USA).iso',
    [string]$Ps2Iso = 'G:\Games\PCSX\Games\Crash Tag Team Racing (USA).iso',
    [string]$XboxDirectory = 'G:\Games\CxbxReloaded\Games\Crash Tag Team Racing (USA)',
    [string]$OutputDirectory = (Join-Path $PSScriptRoot 'content')
)
$ErrorActionPreference = 'Stop'
foreach ($source in @($PspIso, $Ps2Iso, $XboxDirectory)) {
    if (-not (Test-Path -LiteralPath $source)) { throw "Source does not exist: $source" }
}
& python (Join-Path $PSScriptRoot 'tools/import_extra_content.py') `
    --psp-iso $PspIso --ps2-iso $Ps2Iso --xbox-dir $XboxDirectory --output $OutputDirectory
if ($LASTEXITCODE -ne 0) { throw "Content import failed ($LASTEXITCODE); no completed pack activated." }
