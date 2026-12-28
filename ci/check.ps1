param(
    [ValidateSet('windows-headless-debug', 'windows-debug', 'windows-release')][string]$Preset = 'windows-debug',
    [switch]$GuiTests
)
$ErrorActionPreference = 'Stop'
& (Join-Path $PSScriptRoot 'check-layout.ps1')
foreach ($name in @('cmake', 'ninja')) {
    if (-not (Get-Command $name -ErrorAction SilentlyContinue)) { throw "Required tool not found: $name" }
}
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    $enableGuiTests = if ($GuiTests) { 'ON' } else { 'OFF' }
    & cmake --preset $Preset "-DAIOMON_BUILD_GUI_TESTS=$enableGuiTests"
    if ($LASTEXITCODE -ne 0) { throw 'Configure failed' }
    & cmake --build --preset $Preset
    if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
    & ctest --test-dir "build/$Preset" --output-on-failure
    if ($LASTEXITCODE -ne 0) { throw 'Tests failed' }
} finally { Pop-Location }
