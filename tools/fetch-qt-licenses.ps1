param([string]$Version = '6.10.2')
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$manifest = @()
$manifestPath = Join-Path $root "assets/licenses/Qt-$Version/manifest.json"
if (Test-Path -LiteralPath $manifestPath) { Remove-Item -LiteralPath $manifestPath }
foreach ($repo in @('qtbase', 'qtdeclarative', 'qtsvg')) {
    $destination = Join-Path $root "assets/licenses/Qt-$Version/$repo"
    New-Item -ItemType Directory -Force -Path $destination | Out-Null
    $entries = Invoke-RestMethod -Uri "https://api.github.com/repos/qt/$repo/contents/LICENSES?ref=v$Version" -TimeoutSec 60
    if (-not ($entries | Where-Object { $_.type -eq 'file' -and $_.name -eq 'LGPL-3.0-only.txt' })) { throw "License inventory incomplete for $repo." }
    foreach ($entry in $entries) {
        if ($entry.type -ne 'file' -or $entry.name -notmatch '^[A-Za-z0-9_.-]+\.txt$') { continue }
        $uri = "https://raw.githubusercontent.com/qt/$repo/v$Version/LICENSES/$($entry.name)"
        $file = Join-Path $destination $entry.name
        # Stop immediately on HTTP errors (including rate limits). No retry loop.
        Invoke-WebRequest -UseBasicParsing -Uri $uri -OutFile "$file.download" -TimeoutSec 60
        Move-Item -LiteralPath "$file.download" -Destination $file -Force
        $manifest += [pscustomobject]@{ file = "$repo/$($entry.name)"; source = $uri; sha256 = (Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash }
    }
}
$record = @{ schemaVersion = 1; qtVersion = $Version; complete = $true; repositories = @('qtbase', 'qtdeclarative', 'qtsvg'); files = $manifest }
$record | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath "$manifestPath.download" -Encoding UTF8
Move-Item -LiteralPath "$manifestPath.download" -Destination $manifestPath -Force
Write-Output "Saved original Qt $Version license texts (no library source or credentials)."
