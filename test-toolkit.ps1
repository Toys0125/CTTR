$ErrorActionPreference = 'Stop'
$vsRoot = 'C:\Program Files\Microsoft Visual Studio\18\Community'
Import-Module (Join-Path $vsRoot 'Common7/Tools/Microsoft.VisualStudio.DevShell.dll')
Enter-VsDevShell -VsInstallPath $vsRoot -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64'
$toolkitRoot = if ($env:XBOXRECOMP_DIR) { $env:XBOXRECOMP_DIR } else { Join-Path $PSScriptRoot '.toolkit/xboxrecomp' }
Push-Location $toolkitRoot
try {
    rtk proxy .venv/Scripts/python.exe -m pytest tools/disasm tools/recomp -q
    if ($LASTEXITCODE -ne 0) { throw 'Toolkit tests failed' }
} finally {
    Pop-Location
}
