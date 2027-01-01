param([switch]$Data, [switch]$Retry)
$ErrorActionPreference = 'Stop'; $sys = "$env:windir\System32"; $pnp = "$sys\pnputil.exe"; $dir = "$env:ProgramFiles\g30-drivers"; $mark = "$dir\starting-modem.txt"; $log = "$dir\start-modem.log"; $rep = "$sys\DriverStore\FileRepository"
$hk = [Microsoft.Win32.Registry]::LocalMachine
function Write-Log([string]$t) { $l = "$(Get-Date -Format s) $t"; Write-Host $l; $f = New-Object IO.FileStream($log, 'Append', 'Write', 'ReadWrite', 4096, 'WriteThrough'); $b = [Text.Encoding]::UTF8.GetBytes("$l`r`n"); $f.Write($b, 0, $b.Length); $f.Flush($true); $f.Close() }
function Wait-For([scriptblock]$t, [int]$s) { $w = [Diagnostics.Stopwatch]::StartNew(); while (-not (& $t)) { if ($w.Elapsed.TotalSeconds -gt $s) { return $false }; Start-Sleep -Milliseconds 300 }; $true }
function Get-Dev([string]$id) { Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object { $_.InstanceId -like "ACPI\$id\*" } | Select-Object -First 1 }
function Test-Ok([string]$id) { $o = Get-Dev $id; $o -and [int]$o.Problem -eq 0 }
function Get-Service0($id) { "$((Get-PnpDeviceProperty -InstanceId $id -KeyName DEVPKEY_Device_Service -ErrorAction SilentlyContinue).Data)" }
function Set-Value([string]$k, [string]$n, $v, [string]$t = 'DWord') { $r = $hk.OpenSubKey($k, $true); if (-not $r) { throw "$k is missing" }; $r.SetValue($n, $v, $t); $r.Flush(); $r.Close() }
function Start-Once([string]$svc, [string]$id, [scriptblock]$up, [int]$s) { $k = "SYSTEM\CurrentControlSet\Services\$svc"; try { Set-Value $k 'Start' 3; $null = & $pnp /restart-device "$id"; Wait-For $up $s } finally { Set-Value $k 'Start' 4 } }
function Set-Children([bool]$on) {
  $n = 0; $e = $hk.OpenSubKey('SYSTEM\CurrentControlSet\Enum\ACPI\CAPR081E'); if (-not $e) { return $false }
  foreach ($i in $e.GetSubKeyNames()) {
    $drv = "$($e.OpenSubKey($i).GetValue('Driver'))"; if ($drv -notmatch '^\{4d36e97d-e325-11ce-bfc1-08002be10318\}\\\d{4}$') { continue }
    $am = $hk.OpenSubKey("SYSTEM\CurrentControlSet\Control\Class\$drv\0\AMSS", $true); $dt = $hk.OpenSubKey("SYSTEM\CurrentControlSet\Enum\ACPI\CAPR081E\$i\Device Parameters\Desktop", $true); if (-not $am -or -not $dt) { continue }
    [string[]]$rp = @('{2eaf5c83-4fa9-49b3-a247-bfdd66e5655b}'); $c = 1
    if ($on) {
      $rp += '{184C009C-42CC-83FF-8725-13A57C3201EF}'; $c = 2; $d = $dt.CreateSubKey('1'); $d.SetValue('_HID', 'CAPR0889', 'String'); $d.SetValue('FriendlyName', 'MBB QBI Device', 'String')
      foreach ($v in @{ DeviceType = 0x2B; _UID = 0; SupriseRemoval = 1; ChildRemoval = 2; _ADR = 1 }.GetEnumerator()) { $d.SetValue($v.Key, [int]$v.Value, 'DWord') }; $d.Flush(); $d.Close()
    }
    $am.SetValue('RPEC', $rp, 'MultiString'); $dt.SetValue('NumChildren', $c, 'DWord'); $am.Flush(); $dt.Flush(); $n++
  }
  $n -gt 0
}
function Copy-ModemFiles {
  $done = "$dir\modem-files-done.txt"; if (Test-Path $done) { return }
  $base = "$sys\drivers\DriverData\Qualcomm\TFTP"; if (-not (Wait-For { (Test-Ok 'QCOM048B') -and (Test-Path -LiteralPath $base) } 60)) { throw 'The modem file service is not running.' }
  $to = "$base\rfs\msm\mpss"; $null = & "$sys\robocopy.exe" "$dir\rfs" $to /E /R:1 /W:1 /NFL /NDL /NJH /NJS /NP; if ($LASTEXITCODE -ge 8) { throw "The modem files were not copied, robocopy $LASTEXITCODE" }
  $bad = 0; foreach ($f in Get-ChildItem "$dir\rfs" -Recurse -File -Force) { $t = $to + $f.FullName.Substring("$dir\rfs".Length); if (-not (Test-Path -LiteralPath $t) -or (Get-FileHash -LiteralPath $t).Hash -ne (Get-FileHash -LiteralPath $f.FullName).Hash) { $bad++ } }
  if ($bad) { throw "$bad modem files are wrong after copying" }; [IO.File]::WriteAllText($done, 'ok'); Write-Log 'Modem files copied.'
}
Add-Type -TypeDefinition @"
using System; using System.Runtime.InteropServices; using System.Text;
public static class DevPath {
  [StructLayout(LayoutKind.Sequential)] public struct DevInfo { public int cb; public Guid cls; public int inst; public IntPtr res; }
  [StructLayout(LayoutKind.Sequential)] public struct IfData { public int cb; public Guid cls; public int flags; public IntPtr res; }
  [DllImport("setupapi.dll", SetLastError=true)] static extern IntPtr SetupDiCreateDeviceInfoList(IntPtr g, IntPtr h);
  [DllImport("setupapi.dll", SetLastError=true, CharSet=CharSet.Unicode)] static extern bool SetupDiOpenDeviceInfoW(IntPtr s, string id, IntPtr h, int f, ref DevInfo d);
  [DllImport("setupapi.dll", SetLastError=true, CharSet=CharSet.Unicode)] static extern bool SetupDiCreateDeviceInterfaceW(IntPtr s, ref DevInfo d, ref Guid g, string r, int f, ref IfData i);
  [DllImport("setupapi.dll", SetLastError=true, CharSet=CharSet.Unicode)] static extern IntPtr SetupDiCreateDeviceInterfaceRegKeyW(IntPtr s, ref IfData i, int r, int sam, IntPtr inf, string sec);
  [DllImport("setupapi.dll")] static extern bool SetupDiDestroyDeviceInfoList(IntPtr s);
  [DllImport("advapi32.dll", CharSet=CharSet.Unicode)] static extern int RegSetValueExW(IntPtr k, string n, int r, int t, byte[] d, int c);
  [DllImport("advapi32.dll")] static extern int RegFlushKey(IntPtr k);
  [DllImport("advapi32.dll")] static extern int RegCloseKey(IntPtr k);
  public static int Set(string id, string guid, string path) {
    IntPtr s = SetupDiCreateDeviceInfoList(IntPtr.Zero, IntPtr.Zero); if (s == new IntPtr(-1)) return Marshal.GetLastWin32Error();
    try {
      DevInfo d = new DevInfo(); d.cb = Marshal.SizeOf(typeof(DevInfo)); IfData i = new IfData(); i.cb = Marshal.SizeOf(typeof(IfData)); Guid g = new Guid(guid);
      if (!SetupDiOpenDeviceInfoW(s, id, IntPtr.Zero, 0, ref d) || !SetupDiCreateDeviceInterfaceW(s, ref d, ref g, null, 0, ref i)) return Marshal.GetLastWin32Error();
      IntPtr k = SetupDiCreateDeviceInterfaceRegKeyW(s, ref i, 0, 0x2001F, IntPtr.Zero, null); if (k == new IntPtr(-1)) return Marshal.GetLastWin32Error();
      byte[] b = Encoding.Unicode.GetBytes(path + "\0"); int e = RegSetValueExW(k, "Local", 0, 1, b, b.Length); RegFlushKey(k); RegCloseKey(k); return e;
    } finally { SetupDiDestroyDeviceInfoList(s); }
  }
}
"@
if ($Retry) { Remove-Item $mark -Force -ErrorAction SilentlyContinue }
if (Test-Path $mark) { Write-Log 'The last start did not finish, so the modem stays off. Run start-modem.ps1 -Retry to try again.'; return }
if (Get-Dev 'CAPR081E') { Write-Log 'The modem is already running.'; return }
try {
  if (-not (Wait-For { -not @('CAPR04DF', 'CAPR0817', 'QCOM048B', 'QCOM080E', 'CAPR088D' | Where-Object { -not (Test-Ok $_) }) -and (Get-Dev 'QCOM0822') -and [int](Get-PnpDevice -InstanceId 'ACPI\QCOM0809\0' -ErrorAction SilentlyContinue).Problem -eq 0 } 60)) { throw 'A helper device is missing or has a problem.' }
  $rf = $hk.OpenSubKey('SYSTEM\CurrentControlSet\Services\caprfs'); if (-not $rf -or "$($rf.GetValue('ImagePath'))" -notmatch '\\caprfs\.inf_arm64_[0-9a-f]+\\caprfs\.sys$') { throw 'The modem storage service is not the patched one.' }
  $pk = @(Get-ChildItem "$rep\capmodem.inf_arm64_*" -Directory); if ($pk.Count -ne 1) { throw "The modem package was found $($pk.Count) times." }
  $wl = @(Get-ChildItem "$rep\capwlan.inf_arm64_*" -Directory); if ($wl.Count -ne 1) { throw "The WiFi package was found $($wl.Count) times." }
  if (-not (Wait-For { (Get-Service0 (Get-Dev 'QCOM0822').InstanceId) -eq 'capsubsys' } 120)) { throw 'The modem driver is not installed on the device.' }
  Set-Value 'SYSTEM\CurrentControlSet\Services\capsubsys' 'ImagePath' "\SystemRoot\System32\DriverStore\FileRepository\$($pk[0].Name)\capsubsys.sys" 'ExpandString'
  Set-Value 'SYSTEM\CurrentControlSet\Services\capsubsys\Parameters' 'AMSSRestartEnabled' 0
  Copy-ModemFiles
  $x = [DevPath]::Set((Get-Dev 'QCOM048B').InstanceId, '9B8EC8E5-7F1B-4970-A38D-51901FECE0A5', "$rep\$($wl[0].Name)\wlanmdsp.mbn"); if ($x) { throw "The WiFi firmware path was not stored, error $x" }
  [IO.File]::WriteAllText($mark, 'starting'); Write-VolumeCache $env:SystemDrive[0]; $mobile = $false
  if ($Data) {
    $mobile = $true
    foreach ($p in @(('CAPR0883', 'qcgsi'), ('CAPR0870', 'qcipa'))) {
      if (-not (Wait-For { $o = Get-Dev $p[0]; $o -and (Get-Service0 $o.InstanceId) -eq $p[1] } 45)) { Write-Log "$($p[0]) is not there. Mobile data stays off."; $mobile = $false; break }
      if (-not (Start-Once $p[1] (Get-Dev $p[0]).InstanceId { $o = Get-Dev $p[0]; $o -and $o.Status -eq 'OK' } 25)) { Write-Log "$($p[1]) did not start. Mobile data stays off."; $mobile = $false; break }
    }
  }
  $null = Set-Children $mobile; Write-Log 'Starting the modem.'
  $null = Start-Once 'capsubsys' (Get-Dev 'QCOM0822').InstanceId { [bool](Get-Dev 'CAPR081E') } 10
  $ok = Wait-For { $w = Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object { $_.InstanceId -match 'DEV_082B' } | Select-Object -First 1; $w -and $w.Status -eq 'OK' } 60
  Write-Log "Modem problem $([int](Get-Dev 'CAPR081E').Problem), WiFi running: $ok, mobile data: $mobile"
  Start-Sleep 60; Remove-Item $mark -Force; Write-Log 'Windows is still running after 60 seconds, this start counts as good.'
} catch { Write-Log "Not started: $($_.Exception.Message)"; Remove-Item $mark -Force -ErrorAction SilentlyContinue }
