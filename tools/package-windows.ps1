param([string]$QtRoot = '', [switch]$SkipBuild, [switch]$StageOnly)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$qtLicenses = Join-Path $root 'assets/licenses/Qt-6.10.2'
$manifestFile = Join-Path $qtLicenses 'manifest.json'
if (-not $StageOnly -and -not (Test-Path -LiteralPath $manifestFile)) { throw 'Qt license download is incomplete (manifest missing). Resume only after upstream rate limits permit; no distributable ZIP created. -StageOnly permits a local, non-distributable staging directory.' }
if (Test-Path -LiteralPath $manifestFile) {
    $record = Get-Content -LiteralPath $manifestFile -Raw | ConvertFrom-Json
    if ($record.schemaVersion -ne 1 -or $record.qtVersion -ne '6.10.2' -or $record.complete -ne $true -or @($record.files).Count -lt 3) { throw 'Qt license manifest is not complete for this SDK.' }
    foreach ($repo in @('qtbase', 'qtdeclarative', 'qtsvg')) {
        if ($record.repositories -notcontains $repo -or @($record.files | Where-Object { $_.file -eq "$repo/LGPL-3.0-only.txt" }).Count -ne 1) { throw "Qt license inventory missing $repo." }
    }
    foreach ($entry in $record.files) {
    if ($entry.file -notmatch '^(qtbase|qtdeclarative|qtsvg)/[A-Za-z0-9_.-]+\.txt$') { throw 'Invalid license manifest path.' }
    if ((Get-FileHash -LiteralPath (Join-Path $qtLicenses $entry.file) -Algorithm SHA256).Hash -ne $entry.sha256) { throw 'Qt license checksum mismatch.' }
} }
if (-not $QtRoot) { $QtRoot = Join-Path $root '.local/Qt/6.10.2/msvc2022_64' }
if (-not $SkipBuild) { & (Join-Path $PSScriptRoot 'build-windows.ps1') -Preset windows-release -QtRoot $QtRoot -GuiTests }
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$stage = Join-Path $root "dist/Aiomon-0.1.0-windows-x64-$stamp"
New-Item -ItemType Directory -Path $stage | Out-Null
if ($StageOnly) { 'Local staging only. License set/deployment acceptance incomplete. Do not redistribute.' | Set-Content -LiteralPath (Join-Path $stage 'NOT-FOR-DISTRIBUTION.txt') -Encoding UTF8 }
foreach ($name in @('aiomon.exe', 'aiomon-cli.exe')) { Copy-Item -LiteralPath (Join-Path $root "build/windows-release/$name") -Destination $stage }
$savedPath = $env:PATH
try {
    $env:PATH = "$(Join-Path $QtRoot 'bin');$env:PATH"
    # Windows PowerShell turns redirected native stderr warnings into errors.
    # Preserve the warnings as text, but use the native exit code for failure.
    $savedErrorPreference = $ErrorActionPreference
    try {
        $ErrorActionPreference = 'Continue'
        & (Join-Path $QtRoot 'bin/windeployqt.exe') --release --no-translations --no-compiler-runtime --qmldir (Join-Path $root 'qml') (Join-Path $stage 'aiomon.exe') (Join-Path $stage 'aiomon-cli.exe') 2>&1 | ForEach-Object { $_.ToString() }
    } finally { $ErrorActionPreference = $savedErrorPreference }
    if ($LASTEXITCODE -ne 0) { throw 'Qt deployment failed; incomplete staging directory retained.' }
} finally { $env:PATH = $savedPath }
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$vs = & $vswhere -latest -version '[17.0,18.0)' -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$crt = Get-Item -Path (Join-Path $vs 'VC/Redist/MSVC/*/x64/Microsoft.VC143.CRT') | Sort-Object FullName -Descending | Select-Object -First 1
if (-not $crt) { throw 'MSVC redistributable DLL directory was not found.' }
Copy-Item -Path (Join-Path $crt.FullName '*.dll') -Destination $stage
$licenses = Join-Path $stage 'licenses'
New-Item -ItemType Directory -Path $licenses | Out-Null
Copy-Item -LiteralPath (Join-Path $root 'LICENSE'), (Join-Path $root 'THIRD_PARTY_NOTICES.md'), (Join-Path $root 'assets/fonts/QWeather-LICENSE.txt') -Destination $licenses
if (-not (Test-Path -LiteralPath $qtLicenses)) { throw 'Qt license directory missing; do not distribute without it.' }
Copy-Item -LiteralPath $qtLicenses -Destination (Join-Path $licenses 'Qt') -Recurse
$sbom = Join-Path $licenses 'Qt-SBOM'
New-Item -ItemType Directory -Path $sbom | Out-Null
foreach ($module in @('qtbase', 'qtdeclarative', 'qtsvg')) {
    Copy-Item -LiteralPath (Join-Path $QtRoot "sbom/$module-6.10.2.source.spdx") -Destination $sbom
}
Copy-Item -LiteralPath (Join-Path $root 'docs/user-guide.md') -Destination (Join-Path $stage 'README.md')
if ($StageOnly) {
    'Local staging only. License set/deployment acceptance incomplete. Do not redistribute.' | Set-Content -LiteralPath (Join-Path $stage 'NOT-FOR-DISTRIBUTION.txt') -Encoding UTF8
    Write-Output "Local staging directory (no ZIP): $stage"
    return
}
$archive = "$stage.zip"
Compress-Archive -LiteralPath $stage -DestinationPath $archive
Write-Output "Created unsigned development-machine package: $archive"
Write-Output 'Clean-machine, HTTPS and desktop acceptance are still required before release.'
