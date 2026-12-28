param([string]$Version = '6.10.2')

# Run explicitly after authorizing developer dependency installation.
# Uses the official Qt online repository; no system-wide PATH/font changes.
$ErrorActionPreference = 'Stop'
if ($Version -ne '6.10.2') { throw 'This bootstrap is validated only for Qt 6.10.2.' }
$root = Split-Path -Parent $PSScriptRoot
$downloads = Join-Path $root '.local/qt-downloads'
$destination = Join-Path $root '.local/Qt/6.10.2/msvc2022_64'
$null = New-Item -ItemType Directory -Force $downloads, $destination
$repository = 'https://download.qt.io/online/qtsdkrepository/windows_x86/desktop/qt6_6102/qt6_6102'
$metadata = Join-Path $downloads 'Updates.xml'
& curl.exe --fail --location --retry 2 --connect-timeout 20 --max-time 120 --silent --show-error --output $metadata "$repository/Updates.xml"
if ($LASTEXITCODE -ne 0) { throw 'Qt repository metadata download failed.' }
[xml]$xml = Get-Content -LiteralPath $metadata -Raw
$manifest = @()
foreach ($name in @('qt.qt6.6102.win64_msvc2022_64', 'qt.qt6.6102.addons.qtshadertools.win64_msvc2022_64')) {
    $package = $xml.Updates.PackageUpdate | Where-Object { $_.Name -eq $name }
    if (-not $package) { throw "Qt package not found: $name" }
    foreach ($archive in ($package.DownloadableArchives -split ',')) {
        $archive = $archive.Trim()
        $filename = "$($package.Version)$archive"
        $url = "$repository/$name/$filename"
        $local = Join-Path $downloads $filename
        & curl.exe --fail --location --retry 2 --connect-timeout 20 --max-time 90 --silent --show-error --output "$local.sha1" "$url.sha1"
        if ($LASTEXITCODE -ne 0) { throw "Qt checksum download failed: $archive" }
        # SHA-1 is Qt's published transfer checksum, fetched over verified HTTPS.
        $expected = (Get-Content -LiteralPath "$local.sha1" -Raw).Trim().ToLowerInvariant()
        if ($expected -notmatch '^[0-9a-f]{40}$') { throw "Invalid Qt checksum: $archive" }
        $valid = (Test-Path -LiteralPath $local) -and ((Get-FileHash -LiteralPath $local -Algorithm SHA1).Hash.ToLowerInvariant() -eq $expected)
        if (-not $valid) {
            Write-Output "Downloading official Qt archive: $archive"
            & curl.exe --fail --location --retry 2 --connect-timeout 20 --max-time 600 --silent --show-error --output $local $url
            if ($LASTEXITCODE -ne 0) { throw "Qt archive download failed: $archive" }
        }
        if ((Get-FileHash -LiteralPath $local -Algorithm SHA1).Hash.ToLowerInvariant() -ne $expected) {
            throw "Qt archive checksum mismatch: $archive"
        }
        Write-Output "Verified; extracting $archive"
        & tar.exe -xf $local -C $destination
        if ($LASTEXITCODE -ne 0) { throw "Qt archive extraction failed: $archive" }
        $manifest += @{ package = $name; version = $package.Version; archive = $archive; source = $url; sha1 = $expected }
    }
}
$utf8 = New-Object Text.UTF8Encoding($false)
$bin = Join-Path $destination 'bin'
if (-not (Test-Path (Join-Path $bin 'Qt6Core.dll'))) { throw 'Unexpected Qt archive layout.' }
[IO.File]::WriteAllText((Join-Path $bin 'qt.conf'), "[Paths]`nPrefix=..`n", $utf8)
[IO.File]::WriteAllText((Join-Path $downloads 'manifest.json'), ($manifest | ConvertTo-Json -Depth 4), $utf8)
Write-Output 'Qt 6.10.2 MSVC x64 installed under aiomon/.local/Qt (not a deployed application).'
