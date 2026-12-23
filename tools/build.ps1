# Configure and build one CMake preset with the pinned toolchain, and run its tests if it has any.
#   .\tools\build.ps1 wasm-release
#   .\tools\build.ps1 native-debug -Test
param(
    [Parameter(Mandatory = $true)][string]$Preset,
    [switch]$Test
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$env:PATH = "$root\.toolchain\venv\Scripts;$env:PATH"
$env:VCPKG_DISABLE_METRICS = '1'
Push-Location $root
try {
    cmake --preset $Preset
    if ($LASTEXITCODE -ne 0) { throw "Configure failed for $Preset" }
    cmake --build --preset $Preset
    if ($LASTEXITCODE -ne 0) { throw "Build failed for $Preset" }
    if ($Test) {
        ctest --preset $Preset
        if ($LASTEXITCODE -ne 0) { throw "Tests failed for $Preset" }
    }
} finally {
    Pop-Location
}
