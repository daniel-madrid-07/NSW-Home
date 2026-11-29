# The launch screen with an emulator that is not real (issue #16: Lichii's launch screen never went):
#   powershell -NoProfile -ExecutionPolicy Bypass -File tools\emu_standin_test.ps1 [-Layout lichii] [-Exe <build>] [-Wait 20] [-HomeAt <s>]
#
# Runs a build (default this copy's build\dev.exe) on a throw-away data folder of its own
# (data_standin, made new every run: one user, one made-up game, NSWHOME_EMUDATA inside it), with
# build\emu_standin.exe (tools\build_emu_standin.bat) set up as Lichii, the emulator that game starts
# with. -Layout (EMU_STANDIN for the stand-in, e.g. "lichii", "lichii,child", "lichii,separate",
# "eden", "none") says how the stand-in lays its windows out. It starts the game with keys posted to
# NSW-Home's own window and reports when the launch screen went ("revealed" in the log), how
# (the log's lines about it) and the colour in the middle of NSW-Home's window 2 s later, from the
# screen: the stand-in's picture is green (30,160,90), the launch screen black; and 12 s after,
# that the game is still running (NSW-Home did not take it as ended).
# -HomeAt <s>: HOME (NSW-Home's own hotkey message, posted to its window) that many seconds after
# the start. Exit code 0 when the launch screen went within -Wait seconds, 1 when it did not.
# Rules kept: nothing is started while an NSW-Home with a window or an emulator is running; only the
# processes started here are ended, by id; nothing is activated, no key goes anywhere but to
# NSW-Home's window; the stand-in plays no sound.
# -ExpectEnd: the stand-in stops emulation after drawing (stop=<ms>): passes when NSW-Home then takes the
# game as ended by itself within 15 s of the reveal.
param([string]$Layout = "lichii", [string]$Exe = "", [int]$Wait = 20, [double]$HomeAt = -1, [switch]$ExpectEnd)

$root = Split-Path $PSScriptRoot -Parent
if (-not $Exe) { $Exe = Join-Path $root "build\dev.exe" }
$standin = Join-Path $root "build\emu_standin.exe"
$data = Join-Path $root "data_standin"
$log = Join-Path $data "debug.log"
if (-not (Test-Path $standin)) { "NOT STARTED: build\emu_standin.exe missing: run tools\build_emu_standin.bat"; exit 2 }

Add-Type -AssemblyName System.Drawing
Add-Type @"
using System; using System.Text; using System.Runtime.InteropServices;
public class S {
  public delegate bool EnumProc(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc f, IntPtr l);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  public struct RECT { public int L, T, R, B; }
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
}
"@
[void][S]::SetProcessDPIAware()
function Middle($h) { $r = New-Object S+RECT; [void][S]::GetWindowRect($h, [ref]$r); $x = [int](($r.L + $r.R) / 2) - 32; $y = [int](($r.T + $r.B) / 2) - 32
  $b = New-Object Drawing.Bitmap 64, 64; $g = [Drawing.Graphics]::FromImage($b); $g.CopyFromScreen($x, $y, 0, 0, $b.Size)
  $sr = 0; $sg = 0; $sb = 0; for ($i = 0; $i -lt 64; $i += 8) { for ($j = 0; $j -lt 64; $j += 8) { $c = $b.GetPixel($i, $j); $sr += $c.R; $sg += $c.G; $sb += $c.B } }
  $g.Dispose(); $b.Dispose(); "($([int]($sr / 64)),$([int]($sg / 64)),$([int]($sb / 64)))" }
function Running($names) { Get-Process -ErrorAction SilentlyContinue | Where-Object { $names -contains $_.ProcessName } }
function LogHas($pattern) { [bool](Select-String -Path $log -Pattern $pattern -Quiet -ErrorAction SilentlyContinue) }

$busy = @(Running ("Ryujinx", "Ryujinx.Ava", "citron", "eden", "suyu", "sudachi", "yuzu", "lichii", "eglantine")) + @(Running ("NSW-Home", "dev") | Where-Object { $_.MainWindowHandle -ne [IntPtr]::Zero })
if ($busy) { "NOT STARTED: already running (not started by this test): $(($busy | ForEach-Object { "$($_.ProcessName) $($_.Id)" }) -join ', ')"; exit 2 }

if (Test-Path $data) { Remove-Item $data -Recurse -Force }
$emuDir = Join-Path $data "emu\lichii-windows-x86_64"
New-Item -ItemType Directory -Force $data, $emuDir, (Join-Path $data "games"), (Join-Path $data "keys"), (Join-Path $data "appdata") | Out-Null
$emu = Join-Path $emuDir "lichii.exe"
Copy-Item $standin $emu
python (Join-Path $PSScriptRoot "make_fake_nsp.py") (Join-Path $data "games\Juego (ES).nsp") (Join-Path $data "keys") 0100abcd12340000 "0=Juego|Pub" | Out-Null
$cfg = [ordered]@{ dark = $true; sounds = $false; fullscreen = $true; identical = $true; setupDone = $true; friendsAsked = $true; menuStyle = 2
  emuIdent = 1; defaultEmu = "lichii"; currentUser = 0; users = @(@{ id = "00000000000000010000000000000000"; name = "Prueba" })
  ownKeys = (Join-Path $data "keys"); gameDirs = @((Join-Path $data "games")); emulators = @{ lichii = $emu }; pcGames = @() }
# The monitor the menu opens on is the test copies' usual one, when there is such a config to take it from.
$other = Join-Path $root "data\config.json"
if (Test-Path $other) { $m = [regex]::Match((Get-Content $other -Raw -Encoding UTF8), '"monitor":\s*("[^"]*"|-?\d+)'); if ($m.Success) { $cfg.monitor = ($m.Groups[1].Value | ConvertFrom-Json) } }
else { $cfg.monitor = 0 }
[IO.File]::WriteAllText((Join-Path $data "config.json"), ($cfg | ConvertTo-Json -Depth 6), (New-Object Text.UTF8Encoding $false))
Set-Content -Path $log -Value "" -Encoding UTF8

$env:NSWHOME_DATA = $data
$env:NSWHOME_EMUDATA = Join-Path $data "appdata"
$env:NSWHOME_LIVE = ""
$env:EMU_STANDIN = $Layout
"build: $Exe; stand-in layout: $Layout"
$d = Start-Process $Exe -ArgumentList "--background --log --no-setup" -PassThru
$emuPids = @(); $code = 1
try {
  Start-Sleep 3; $d.Refresh(); $h = $d.MainWindowHandle
  function Key($vk) { $null = [S]::PostMessage($h, 0x100, [IntPtr]$vk, [IntPtr]0) }
  Key 0x0D; Start-Sleep 1; if (-not (LogHas 'launch lichii')) { Key 0x0D }
  $sw = [Diagnostics.Stopwatch]::StartNew(); $revealed = $null; $homeSent = $false
  while ($sw.Elapsed.TotalSeconds -lt $Wait) {
    Start-Sleep -Milliseconds 50; $t = [Math]::Round($sw.Elapsed.TotalSeconds, 1)
    if (-not $emuPids) { $emuPids = @(Get-CimInstance Win32_Process -Filter "ParentProcessId=$($d.Id)" -ErrorAction SilentlyContinue | ForEach-Object { [uint32]$_.ProcessId }) }
    if ($HomeAt -ge 0 -and -not $homeSent -and $t -ge $HomeAt) { $homeSent = $true; $null = [S]::PostMessage($h, 0x312, [IntPtr]1, [IntPtr]0); "HOME posted at $t s" }
    if (LogHas 'revealed') { $revealed = $t; break }
  }
  if ($revealed) { "REVEALED at $revealed s after the start"; $code = 0 } else { "NOT REVEALED within $Wait s: the launch screen is still up" }
  Start-Sleep 2; "middle of NSW-Home's window on screen: $(Middle $h)"
  if ($revealed -and $ExpectEnd) { $ended = $false; for ($i = 0; $i -lt 130 -and -not $ended; $i++) { Start-Sleep -Milliseconds 100; $ended = LogHas 'close requested|game exited' }
    "after the stop: NSW-Home took the game as ended=$ended"; if (-not $ended) { $code = 1 } }
  elseif ($revealed) { Start-Sleep 10; $alive = @($emuPids | Where-Object { Get-Process -Id $_ -ErrorAction SilentlyContinue }).Count -gt 0
    "12 s after: emulator still running=$alive, NSW-Home took it as ended=$(LogHas 'close requested|game exited')"; if (-not $alive) { $code = 1 } }
} finally {
  foreach ($p in $emuPids) { Get-CimInstance Win32_Process -Filter "ParentProcessId=$p" -ErrorAction SilentlyContinue | ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
    Stop-Process -Id $p -Force -ErrorAction SilentlyContinue }
  Stop-Process -Id $d.Id -Force -ErrorAction SilentlyContinue
  "log:"; Get-Content $log -Encoding UTF8 | Where-Object { $_ -match 'launch|emulator window|render surface|ready|revealed|Home|no render|following|another window' } | ForEach-Object { "  $_" }
}
exit $code
