param([Parameter(Mandatory = $true)][string]$SourceDirectory)

# Maintainer-only import, never invoked by CMake, the application or the tests.
# The explicit source must be the skin directory, not a user settings/cache directory.
$ErrorActionPreference = 'Stop'
$project = Split-Path -Parent $PSScriptRoot
$utf8 = New-Object Text.UTF8Encoding($false, $true)
$snapshots = @()
foreach ($relative in @('Calendar.ini', '@Resources/Dashboard.inc', '@Resources/Grid.inc', '@Resources/Hours.inc')) {
    $path = Join-Path $SourceDirectory $relative
    $bytes = [IO.File]::ReadAllBytes($path)
    $hash = [Security.Cryptography.SHA256]::Create()
    try { $digest = ([BitConverter]::ToString($hash.ComputeHash($bytes))).Replace('-', '').ToLowerInvariant() }
    finally { $hash.Dispose() }
    $sections = @()
    $name = ''
    $options = @()
    foreach ($line in ([IO.File]::ReadAllText($path, $utf8) -split '\r?\n')) {
        if ($line -match '^\[([^\]]+)\]$') {
            if ($name) { $sections += @{ name = $name; options = @($options) } }
            $name = $Matches[1]
            $options = @()
        } elseif ($line -match '^([^;=]+)=(.*)$' -and $name) {
            $options += @{ name = $Matches[1].Trim(); value = $Matches[2] }
        }
    }
    if ($name) { $sections += @{ name = $name; options = @($options) } }
    # Only visual meter/style definitions, not fetch commands, local settings or credentials.
    $visual = @($sections | Where-Object {
        $_.name -match '^Style|Style$' -or ($_.options | Where-Object { $_.name -eq 'Meter' })
    })
    $snapshots += @{ source = $relative; sha256 = $digest; sections = $visual }
}
$settings = @{}
$allowed = @('Scale', 'FontFace', 'Background', 'Border', 'Text', 'Muted', 'Dim',
    'Accent', 'AccentText', 'Holiday', 'Workday')
# Never read Settings.local.inc. Never serialize Host, key, location or monitor settings.
foreach ($line in ([IO.File]::ReadAllText((Join-Path $SourceDirectory '@Resources/Settings.inc'), $utf8) -split '\r?\n')) {
    if ($line -match '^([^;=]+)=(.*)$' -and $allowed -contains $Matches[1].Trim()) {
        $settings[$Matches[1].Trim()] = $Matches[2]
    }
}
$result = @{ schemaVersion = 1; status = 'source-only-pending-desktop-confirmation';
    constants = @{ PanelOffset = 200; SecondHand = '214,112,104,255' };
    appearance = $settings; files = @($snapshots) }
$output = Join-Path $project 'docs/reference/source-layout.json'
[IO.Directory]::CreateDirectory((Split-Path -Parent $output)) | Out-Null
[IO.File]::WriteAllText($output, ($result | ConvertTo-Json -Depth 10) + "`n", $utf8)
Write-Output "Imported visual-only definitions into docs/reference/source-layout.json ($($snapshots.Count) sources)."
