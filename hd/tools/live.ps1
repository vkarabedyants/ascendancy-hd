# Runs the packaged game in a real window and takes pictures of it.
#   pwsh -File live.ps1 -Out <folder> -Keys "move:5:5,-420,click:318:317" -Steps "wait:10;shot:map;key:7B;wait:1;shot:map_f12"
#        [-Size 1440x1080] [-Full] [-Variant antagonizer] [-Data en]
# -Keys is the engine's own scripted input (one step a frame, clicks in 640x480 coordinates): the user's mouse stays free.
# A step 'key:<virtual key code>' is posted to the window. 'click:x:y', 'wheel:x:y:n' and 'type:12+0D'
# (keys together) use the real mouse and keyboard: nobody may touch them meanwhile. 'sound' measures how loud the game is.
param([string]$Out, [string]$Steps, [string]$Size = '1440x1080', [string]$Keys = '', [string]$Variant = 'standard', [string]$Data = 'ua', [switch]$Full, [string]$Exe = "")
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
Add-Type -TypeDefinition @'
using System; using System.Runtime.InteropServices;
public static class Win {
  [StructLayout(LayoutKind.Sequential)] public struct R { public int l, t, r, b; }
  [DllImport("user32")] public static extern bool SetProcessDpiAwarenessContext(IntPtr c);
  [DllImport("user32")] public static extern bool GetClientRect(IntPtr h, out R r);
  [DllImport("user32")] public static extern bool GetWindowRect(IntPtr h, out R r);
  [DllImport("user32")] public static extern bool SetWindowPos(IntPtr h, IntPtr a, int x, int y, int w, int g, uint f);
  [DllImport("user32")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint f);
  [StructLayout(LayoutKind.Sequential)] public struct P { public int x, y; }
  [DllImport("user32")] public static extern bool ClientToScreen(IntPtr h, ref P p);
  [DllImport("user32")] public static extern bool GetCursorPos(out P p);
  [DllImport("user32")] public static extern bool SetCursorPos(int x, int y);
  [DllImport("user32")] public static extern IntPtr WindowFromPoint(P p);
  [DllImport("user32")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32")] public static extern void mouse_event(uint f, int x, int y, int d, IntPtr e);
  [DllImport("user32")] public static extern void keybd_event(byte v, byte scan, uint f, IntPtr e);
  [DllImport("user32")] public static extern uint MapVirtualKey(uint v, uint t);
}
// The loudness of one process (Windows Core Audio).
[ComImport, Guid("BCDE0395-E52F-467C-8E3D-C4579291692E")] class Devices { }
[ComImport, Guid("A95664D2-9614-4F35-A746-DE8DB63617E6"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IDevices { int A(); [PreserveSig] int GetDefault(int flow, int role, out IDevice d); }
[ComImport, Guid("D666063F-1587-4E43-81F1-B948E807363F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IDevice { [PreserveSig] int Activate(ref Guid id, int ctx, IntPtr p, [MarshalAs(UnmanagedType.IUnknown)] out object o); }
[ComImport, Guid("77AA99A0-1BD6-484F-8BC7-2C654C9A9B6F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IManager { int A(); int B(); [PreserveSig] int GetSessions(out ISessions s); }
[ComImport, Guid("E2F5BB11-0570-40CA-ACDD-3AA01277DEE8"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface ISessions { [PreserveSig] int GetCount(out int n); [PreserveSig] int GetSession(int i, [MarshalAs(UnmanagedType.IUnknown)] out object s); }
[ComImport, Guid("bfb7ff88-7239-4fc9-8fa2-07c950be9c6d"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface ISession2 { int A(); int B(); int C(); int D(); int E(); int F(); int G(); int H(); int I(); int J(); int K(); [PreserveSig] int GetProcessId(out uint id); }
[ComImport, Guid("C02216F6-8C67-4B5B-9D00-D008E73E0064"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IMeter { [PreserveSig] int GetPeak(out float v); }
public static class Loud {
  public static float Of(int pid) {
    IDevice d; ((IDevices)new Devices()).GetDefault(0, 1, out d); if (d == null) return -1;
    var id = typeof(IManager).GUID; object o; d.Activate(ref id, 23, IntPtr.Zero, out o);
    ISessions all; ((IManager)o).GetSessions(out all); int n; all.GetCount(out n); float best = -1;
    for (int i = 0; i < n; i++) { object s; all.GetSession(i, out s); uint p; ((ISession2)s).GetProcessId(out p);
      if (p == pid) { float v; ((IMeter)s).GetPeak(out v); best = Math.Max(best, v); } }
    return best;
  }
}
'@
function Save-Shot([IntPtr]$h, [string]$path) {
  $r = New-Object Win+R; [void][Win]::GetClientRect($h, [ref]$r)
  $b = New-Object System.Drawing.Bitmap ([Math]::Max(1, $r.r)), ([Math]::Max(1, $r.b))
  $g = [System.Drawing.Graphics]::FromImage($b); $dc = $g.GetHdc()
  [void][Win]::PrintWindow($h, $dc, 3)  # the client area, as the compositor has it
  $g.ReleaseHdc($dc); $g.Dispose(); $b.Save($path); $b.Dispose()
}
# The real mouse to (x, y) of the 640x480 screen; stops when another window is there.
function Move-Real([IntPtr]$h, [double]$x, [double]$y) {
  $r = New-Object Win+R; [void][Win]::GetClientRect($h, [ref]$r); $z = [Math]::Min($r.r / 640, $r.b / 480)
  $q = New-Object Win+P; $q.x = [int](($r.r - 640 * $z) / 2 + ($x + 0.5) * $z); $q.y = [int](($r.b - 480 * $z) / 2 + ($y + 0.5) * $z)
  [void][Win]::ClientToScreen($h, [ref]$q)
  if ([Win]::WindowFromPoint($q) -ne $h) { throw "another window is over the game at $x, $y" }
  [void][Win]::SetCursorPos($q.x, $q.y); Start-Sleep -Milliseconds 120
}
function Send-Key([byte]$v, [bool]$up) { [Win]::keybd_event($v, [byte][Win]::MapVirtualKey($v, 0), ($up ? 2 : 0), 0) }
[void][Win]::SetProcessDpiAwarenessContext([IntPtr](-4))
$root = (Resolve-Path "$PSScriptRoot\..\..\AscendancyHD").Path
New-Item -ItemType Directory -Force "$Out\saves" | Out-Null
$Out = (Resolve-Path $Out).Path
Copy-Item "$root\saves\*" "$Out\saves" -Force
$a = "--data data\$Data --hd hd --save-dir `"$Out\saves`" --fixes --variant $Variant $($Full ? '--fullscreen' : '--window')"
if ($Keys) { $a += " --keys $Keys" }
if ($Data -eq 'ua') { $a += ' --strings lang\uk.txt' }
$t0 = Get-Date
$p = Start-Process ($Exe ? $Exe : "$root\engine\AscendancyHD.exe") $a -WorkingDirectory $root -PassThru
while (-not $p.HasExited -and $p.MainWindowHandle -eq 0) { Start-Sleep -Milliseconds 50; $p.Refresh() }
"window after {0:n1} s: {1}" -f ((Get-Date) - $t0).TotalSeconds, $p.MainWindowTitle
$h = $p.MainWindowHandle; $c = New-Object Win+R; $o = New-Object Win+R
$w, $g = $Size -split 'x' | ForEach-Object { [int]$_ }
[void][Win]::GetClientRect($h, [ref]$c); [void][Win]::GetWindowRect($h, [ref]$o)
if (-not $Full) { [void][Win]::SetWindowPos($h, [IntPtr]::Zero, 0, 0, $w + ($o.r - $o.l - $c.r), $g + ($o.b - $o.t - $c.b), 0x14) }
$mouse = New-Object Win+P; [void][Win]::GetCursorPos([ref]$mouse)
if ($Steps -match 'click:|wheel:|type:') { [void][Win]::SetWindowPos($h, [IntPtr](-1), 0, 0, 0, 0, 3) }  # over the others
try { foreach ($s in $Steps -split ';') {
  if ($p.HasExited) { "exited with code $($p.ExitCode) before '$s'"; break }
  $k, $x, $y, $n = $s -split ':'
  switch ($k) {
    'wait' { Start-Sleep -Milliseconds ([int](1000 * [double]$x)) }
    'shot' { Save-Shot $h "$Out\$x.png"; "$x" }
    'sound' { $m = -1; 1..40 | ForEach-Object { $m = [Math]::Max($m, [Loud]::Of($p.Id)); Start-Sleep -Milliseconds 50 }; "loudest in 2 s: {0:n3} (-1: no sound stream)" -f $m }
    'click' { Move-Real $h $x $y; [Win]::mouse_event(2, 0, 0, 0, 0); Start-Sleep -Milliseconds 90; [Win]::mouse_event(4, 0, 0, 0, 0); Start-Sleep -Milliseconds 150 }
    'wheel' { Move-Real $h $x $y; 1..[Math]::Abs([int]$n) | ForEach-Object { [Win]::mouse_event(0x800, 0, 0, 120 * [Math]::Sign([int]$n), 0); Start-Sleep -Milliseconds 120 } }
    'type' {
      if ([Win]::GetForegroundWindow() -ne $h) { throw 'the game has no keyboard focus' }
      $v = @($x -split '\+' | ForEach-Object { [Convert]::ToByte($_, 16) })
      $v | ForEach-Object { Send-Key $_ $false; Start-Sleep -Milliseconds 50 }; [array]::Reverse($v); $v | ForEach-Object { Send-Key $_ $true; Start-Sleep -Milliseconds 50 } }
    'key' { $v = [Convert]::ToInt32($x, 16); [void][Win]::PostMessage($h, 0x100, $v, 1); Start-Sleep -Milliseconds 60; [void][Win]::PostMessage($h, 0x101, $v, 0xC0000001) }
  }
} } catch { "STOPPED at '$s': $_" }
[void][Win]::SetCursorPos($mouse.x, $mouse.y)
$p.Refresh()
if (-not $p.HasExited) {
  "memory {0:n0} MB, processor {1:n1} s of {2:n1} s" -f ($p.WorkingSet64 / 1MB), $p.TotalProcessorTime.TotalSeconds, ((Get-Date) - $t0).TotalSeconds
  [void]$p.CloseMainWindow(); if (-not $p.WaitForExit(5000)) { 'did not close in 5 s'; $p.Kill() } else { "closed, code $($p.ExitCode)" }
}
