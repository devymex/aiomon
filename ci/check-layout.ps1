param([string]$Root = (Split-Path -Parent $PSScriptRoot))

$ErrorActionPreference = 'Stop'
$Root = [IO.Path]::GetFullPath($Root)
$utf8 = New-Object Text.UTF8Encoding($false, $true)
$required = @('CMakeLists.txt', 'CMakePresets.json', 'LICENSE', 'README.md',
    'src/core/calendar.cpp', 'src/services/config.cpp', 'src/cli/main.cpp',
    'src/app/main.cpp', 'qml/Main.qml', 'tests/unit/test_calendar.cpp')
foreach ($name in $required) {
    if (-not (Test-Path -LiteralPath (Join-Path $Root $name) -PathType Leaf)) {
        throw "Missing project file: $name"
    }
}
$presets = [IO.File]::ReadAllText((Join-Path $Root 'CMakePresets.json'), $utf8) | ConvertFrom-Json
foreach ($name in @('windows-headless-debug', 'windows-debug', 'windows-release', 'linux-headless-debug', 'linux-debug', 'linux-release')) {
    if (-not ($presets.configurePresets | Where-Object { $_.name -eq $name })) { throw "Missing preset: $name" }
}
$cmake = [IO.File]::ReadAllText((Join-Path $Root 'CMakeLists.txt'), $utf8)
foreach ($match in [regex]::Matches($cmake, '(?:src|tests|qml)/[A-Za-z0-9_./-]+\.(?:cpp|h|qml)')) {
    if (-not (Test-Path -LiteralPath (Join-Path $Root $match.Value))) { throw "Missing CMake input: $($match.Value)" }
}
function Get-ProjectFiles([string]$Directory) {
    foreach ($entry in (Get-ChildItem -LiteralPath $Directory -Force)) {
        if ($entry.PSIsContainer -and $entry.Name -in @('build', 'dist', '.local', '.git')) { continue }
        if ($entry.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Unexpected link: $($entry.Name)" }
        if ($entry.PSIsContainer) { Get-ProjectFiles $entry.FullName } else { $entry }
    }
}
$files = @(Get-ProjectFiles $Root)
foreach ($file in $files) {
    if ($file.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Unexpected link: $($file.Name)" }
    if ($file.Extension -in @('.ttf', '.png', '.ico')) { continue }
    $text = [IO.File]::ReadAllText($file.FullName, $utf8)
    if ($text.Contains([char]0)) { throw "NUL byte in text source: $($file.Name)" }
    if ($file.Extension -eq '.json') { $null = $text | ConvertFrom-Json }
    foreach ($line in ($text -split '\r?\n')) {
        if ($line -match '[ \t]+$' -and $file.FullName -notmatch '[\\/]assets[\\/]licenses[\\/]') { throw "Trailing whitespace: $($file.Name)" }
    }
    $relative = $file.FullName.Substring($Root.Length).Replace('\', '/')
    if ($relative -match '^/(?:src|qml)/' -and $text -match 'ShiriCalendar|Settings\.local\.inc|\.\./\.\./\.\./') {
        throw "Legacy runtime dependency: $relative"
    }
}
Write-Output "Static layout/UTF-8/preset/source checks passed ($($files.Count) files). Not a compile or runtime test."
