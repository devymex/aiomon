param(
    [ValidateSet('windows-headless-debug', 'windows-debug', 'windows-release')]
    [string]$Preset = 'windows-debug',
    [string]$QtRoot = '',
    [switch]$GuiTests
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if (-not $QtRoot) { $QtRoot = Join-Path $root '.local/Qt/6.10.2/msvc2022_64' }
if (-not (Test-Path (Join-Path $QtRoot 'lib/cmake/Qt6/Qt6Config.cmake'))) {
    throw 'Qt MSVC SDK not found; pass -QtRoot or explicitly install it first.'
}
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
if (-not (Test-Path $vswhere)) { throw 'Visual Studio Build Tools are not installed.' }
$vs = & $vswhere -latest -version '[17.0,18.0)' -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'MSVC 2022 x64 C++ tools were not found.' }
$devCmd = Join-Path $vs 'Common7/Tools/VsDevCmd.bat'
$original = @{}
Get-ChildItem Env: | ForEach-Object { $original[$_.Name] = $_.Value }
try {
    # Import compiler environment only into this process, never the system/user PATH.
    $command = '"{0}" -no_logo -arch=x64 -host_arch=x64 >nul && set' -f $devCmd
    $lines = & cmd.exe /d /s /c $command
    if ($LASTEXITCODE -ne 0) { throw 'MSVC developer environment initialization failed.' }
    foreach ($line in $lines) {
        if ($line -match '^([^=]+)=(.*)$') { Set-Item -LiteralPath "Env:$($Matches[1])" -Value $Matches[2] }
    }
    $localTools = Join-Path $root '.local/tooling/Scripts'
    $env:PATH = "$localTools;$(Join-Path $QtRoot 'bin');$env:PATH"
    $env:CMAKE_PREFIX_PATH = $QtRoot
    & (Join-Path $root 'ci/check.ps1') -Preset $Preset -GuiTests:$GuiTests
} finally {
    Get-ChildItem Env: | Where-Object { -not $original.ContainsKey($_.Name) } | ForEach-Object { Remove-Item -LiteralPath "Env:$($_.Name)" }
    foreach ($key in $original.Keys) { Set-Item -LiteralPath "Env:$key" -Value $original[$key] }
}
