param([Parameter(Mandatory=$true)][string]$Executable, [switch]$VerifyLocalQt)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$exe = (Resolve-Path -LiteralPath $Executable).Path
$stream = [IO.File]::OpenRead($exe)
try {
    $binary = New-Object IO.BinaryReader($stream)
    $stream.Position = 0x3c
    $pe = $binary.ReadInt32()
    $stream.Position = $pe + 24 + 68
    if ($binary.ReadUInt16() -ne 2) { throw 'GUI executable does not use the Windows GUI subsystem.' }
} finally { $stream.Dispose() }
$data = Join-Path $root ('.local/tests/window-smoke-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force -Path (Join-Path $data 'cache') | Out-Null
$year = (Get-Date).Year
# No provider access: valid cached annual fixture and no Host/Key.
$holiday = @{ schemaVersion=1; kind='holiday'; identity="$year"; attemptedAt=1; fetchedAt=1;
    data=@(@{ date="$year-01-01"; holiday=$true; name='Synthetic smoke fixture' }) }
$utf8 = New-Object Text.UTF8Encoding($false)
[IO.File]::WriteAllText((Join-Path $data "cache/holiday-$year.json"), ($holiday | ConvertTo-Json -Depth 5), $utf8)
Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;
public static class AiomonWindowSmoke {
    public delegate bool EnumProc(IntPtr h, IntPtr p);
    [DllImport("user32.dll")] static extern bool EnumWindows(EnumProc proc, IntPtr p);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetWindowText(IntPtr h, StringBuilder title, int count);
    [DllImport("user32.dll", EntryPoint="GetWindowLongW")] static extern int GetWindowLong(IntPtr h, int index);
    [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint msg, IntPtr w, IntPtr l);
    public static IntPtr Find(uint pid) {
        IntPtr found=IntPtr.Zero;
        EnumWindows((h,p)=>{ uint id; GetWindowThreadProcessId(h,out id); var text=new StringBuilder(256); GetWindowText(h,text,256);
            if(id==pid && text.ToString()=="Aiomon") { found=h; return false; } return true; }, IntPtr.Zero);
        return found;
    }
    public static bool IsTool(IntPtr h) { int style=GetWindowLong(h,-20); return (style & 0x80)!=0 && (style & 0x40000)==0; }
    public static IntPtr WaitForPanel(uint pid) {
        var watch=System.Diagnostics.Stopwatch.StartNew();
        while(watch.ElapsedMilliseconds<10000) {
            IntPtr h=Find(pid); if(h!=IntPtr.Zero && IsTool(h) && IsWindowVisible(h)) return h;
            System.Threading.Thread.Sleep(20); // Bounded application-readiness check, not a build-job poll.
        }
        return IntPtr.Zero;
    }
    public static string Windows(uint pid) {
        var titles=new List<string>();
        EnumWindows((h,p)=>{ uint id; GetWindowThreadProcessId(h,out id); if(id==pid) {
            var title=new StringBuilder(512); GetWindowText(h,title,512); titles.Add(title.ToString());
        } return true; },IntPtr.Zero);
        return String.Join(" | ",titles);
    }
}
'@
$first = $null
$second = $null
try {
    $arguments = '--data-dir "' + $data + '"'
    $first = Start-Process -FilePath $exe -ArgumentList $arguments -PassThru
    $null = $first.Handle # Retain a native handle so PowerShell can read exit codes after exit.
    if (-not $first.WaitForInputIdle(10000)) { throw 'First GUI did not become input-idle.' }
    if ($first.HasExited) { throw 'First GUI exited before inspection.' }
    $window = [AiomonWindowSmoke]::WaitForPanel($first.Id)
    if ($window -eq [IntPtr]::Zero) { throw "First panel did not become visible: $([AiomonWindowSmoke]::Windows($first.Id))" }
    if ($VerifyLocalQt) {
        $modules = @($first.Modules | Where-Object { $_.ModuleName -like 'Qt6*.dll' })
        if ($modules.Count -eq 0) { throw 'No Qt runtime modules were observed.' }
        foreach ($module in $modules) {
            if ((Split-Path -Parent $module.FileName) -ne (Split-Path -Parent $exe)) { throw 'A Qt runtime DLL loaded from outside the staging directory.' }
        }
    }
    $second = Start-Process -FilePath $exe -ArgumentList $arguments -PassThru
    $null = $second.Handle
    $ended = $second.WaitForExit(10000)
    if (-not $ended -or $second.ExitCode -ne 0) { throw "Second launch failed to acknowledge the first instance (exited=$ended, code=$($second.ExitCode), firstExited=$($first.HasExited), windows=$([AiomonWindowSmoke]::Windows($second.Id)))." }
    $window = [AiomonWindowSmoke]::Find($first.Id)
    if ($window -eq [IntPtr]::Zero) { throw 'Main panel native window not found.' }
    if (-not [AiomonWindowSmoke]::IsTool($window)) { throw 'Main panel is not a native tool window, or has APPWINDOW.' }
    if (-not [AiomonWindowSmoke]::PostMessage($window, 0x10, [IntPtr]::Zero, [IntPtr]::Zero)) { throw 'Could not request normal GUI close.' }
    if (-not $first.WaitForExit(10000) -or $first.ExitCode -ne 0) { throw 'GUI failed to quit normally.' }
    Write-Output 'PASS: Windows GUI PE subsystem, actual GUI startup, second-launch acknowledgement, native TOOLWINDOW/no APPWINDOW and normal exit. Synthetic offline directory retained.'
    if ($VerifyLocalQt) { Write-Output 'PASS: observed Qt6 runtime DLLs loaded from the staging directory, not the development SDK.' }
    Write-Output 'This is not Explorer/tray icon counting, visual taskbar, all-DPI, clean-machine or long-run acceptance.'
} finally {
    # Only processes created above are eligible; never search for or stop a user's running Aiomon.
    foreach ($child in @($second, $first)) {
        if ($null -ne $child -and -not $child.HasExited) { Stop-Process -Id $child.Id -Force }
    }
}
