$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    rtk cmake -S . -B build -G 'Visual Studio 18 2026' -A x64
    if ($LASTEXITCODE -ne 0) { throw 'CMake configure failed' }
    rtk cmake --build build --config RelWithDebInfo --parallel 4 --target crash_tag_team_racing
    if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
} finally {
    Pop-Location
}
