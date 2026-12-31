# Starts Ascendancy.
#   -Mode neural : DOSBox renders 640x480 1:1, Magpie upscales it to fullscreen with a neural network
#   -Mode hd|sharp|crt : DOSBox fullscreen with the matching shader preset (configs\<mode>.conf)
#   -Lang ua|en  : selects the data archives via GAME\COB.CFG
param(
    [ValidateSet('neural', 'hd', 'sharp', 'crt')][string]$Mode = 'neural',
    [string]$Exe = 'ASCEND.EXE',
    [ValidateSet('ua', 'en')][string]$Lang = 'ua',
    [string[]]$ExtraConf = @()
)

$root   = Split-Path -Parent $PSScriptRoot
$game   = Join-Path $root 'GAME'
$dosbox = Join-Path $root 'DOSBox\dosbox.exe'
$magpie = Join-Path $root 'Magpie\Magpie.exe'
$config = Join-Path $root 'Magpie\config\config.json'

$cobList = Join-Path $game "COB-$($Lang.ToUpper()).CFG"
if (Test-Path $cobList) { Copy-Item $cobList (Join-Path $game 'COB.CFG') -Force }

$dosboxArgs = @('--conf', '"configs\ascendancy.conf"', '--conf', "`"configs\$Mode.conf`"")
foreach ($c in $ExtraConf) { $dosboxArgs += @('--conf', "`"$c`"") }
$dosboxArgs += "`"GAME\$Exe`""

if ($Mode -ne 'neural') {
    Start-Process -FilePath $dosbox -WorkingDirectory $root -ArgumentList $dosboxArgs
    return
}

# Magpie matches the profile by the exact executable path, so point it at this copy of DOSBox.
$settings = $null
if (Test-Path $config) {
    try { $settings = Get-Content $config -Raw -Encoding UTF8 | ConvertFrom-Json } catch { $settings = $null }
}
if (-not $settings) {
    $settings = Get-Content (Join-Path $PSScriptRoot 'magpie-config.template.json') -Raw -Encoding UTF8 | ConvertFrom-Json
}
$dosboxProfile = $settings.profiles | Where-Object { $_.name -eq 'Ascendancy (DOSBox)' } | Select-Object -First 1
if ($dosboxProfile -and $dosboxProfile.pathRule -ne $dosbox) {
    $dosboxProfile.pathRule = $dosbox
    $json = $settings | ConvertTo-Json -Depth 20
    [IO.File]::WriteAllText($config, $json, (New-Object Text.UTF8Encoding $false))
}

$startedMagpie = $false
if (-not (Get-Process Magpie -ErrorAction SilentlyContinue)) {
    Start-Process -FilePath $magpie -ArgumentList '-t' -WorkingDirectory (Split-Path $magpie)
    $startedMagpie = $true
    Start-Sleep -Seconds 2
}

# Window size in physical pixels: one DOS pixel = one screen pixel before upscaling.
$env:SDL_WINDOWS_DPI_SCALING = '0'
$dos = Start-Process -FilePath $dosbox -WorkingDirectory $root -PassThru -ArgumentList $dosboxArgs

# Magpie scales only the active window, and Windows may open DOSBox behind the others: bring it to the front.
Add-Type -Namespace Ascendancy -Name Win -MemberDefinition @'
[DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
[DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
[DllImport("user32.dll")] public static extern void keybd_event(byte key, byte scan, uint flags, IntPtr extra);
'@
for ($i = 0; $i -lt 50 -and -not $dos.HasExited; $i++) {
    Start-Sleep -Milliseconds 200
    $dos.Refresh()
    $window = $dos.MainWindowHandle
    if ($window -eq [IntPtr]::Zero) { continue }
    if ([Ascendancy.Win]::GetForegroundWindow() -eq $window) { break }
    # Windows lets a background program change the active window only right after a key press; F15 does nothing.
    [Ascendancy.Win]::keybd_event(0x7E, 0, 0, [IntPtr]::Zero)
    [Ascendancy.Win]::keybd_event(0x7E, 0, 2, [IntPtr]::Zero)
    [void][Ascendancy.Win]::SetForegroundWindow($window)
}
$dos.WaitForExit()

if ($startedMagpie) {
    Get-Process Magpie -ErrorAction SilentlyContinue | Stop-Process -Force
}
