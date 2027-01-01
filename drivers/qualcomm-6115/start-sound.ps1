param([switch]$Retry)
$ErrorActionPreference = 'Stop'; $sys = "$env:windir\System32"; $dir = "$env:ProgramFiles\g30-drivers"; $mark = "$dir\starting-sound.txt"; $log = "$dir\start-sound.log"; $hk = [Microsoft.Win32.Registry]::LocalMachine; $svc = 'SYSTEM\CurrentControlSet\Services\capsubsys'
function Write-Log([string]$t) { $l = "$(Get-Date -Format s) $t"; Write-Host $l; $f = New-Object IO.FileStream($log, 'Append', 'Write', 'ReadWrite', 4096, 'WriteThrough'); $b = [Text.Encoding]::UTF8.GetBytes("$l`r`n"); $f.Write($b, 0, $b.Length); $f.Flush($true); $f.Close() }
function Wait-For([scriptblock]$t, [int]$s) { $w = [Diagnostics.Stopwatch]::StartNew(); while (-not (& $t)) { if ($w.Elapsed.TotalSeconds -gt $s) { return $false }; Start-Sleep -Milliseconds 300 }; $true }
function Get-Dev([string]$id) { Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object { $_.InstanceId -match "^(ACPI|QCMS|ADSP|ADCM|AUDD)\\.*$id" } | Select-Object -First 1 }
function Test-Ok([string]$id) { $o = Get-Dev $id; $o -and $o.Status -eq 'OK' -and [int]$o.Problem -eq 0 }
function Set-Start([int]$n) { $k = $hk.OpenSubKey($svc, $true); $k.SetValue('Start', $n, 'DWord'); $k.Flush(); $k.Close() }
if ($Retry) { Remove-Item $mark -Force -ErrorAction SilentlyContinue }
if (Test-Path $mark) { Write-Log 'The last start did not finish, so sound stays off. Run start-sound.ps1 -Retry to try again.'; return }
try {
  $d = Get-Dev 'CAPR081D'; if (-not $d) { throw 'This firmware has no audio processor device.' }
  foreach ($x in 'CAPR04DF', 'CAPR088D', 'QCOM04DC', 'CAPR081E') { if (-not (Wait-For { $o = Get-Dev $x; $o -and [int]$o.Problem -eq 0 } 40)) { throw "$x is not running. Start the modem first." } }
  if ("$($hk.OpenSubKey($svc).GetValue('ImagePath'))" -notmatch 'capmodem\.inf_') { throw 'The modem driver path is wrong. Run start-modem.ps1 first.' }
  [IO.File]::WriteAllText($mark, 'starting'); Write-VolumeCache $env:SystemDrive[0]
  if (-not (Test-Ok 'CAPR081D')) { Write-Log 'Starting the audio processor.'; try { Set-Start 3; $null = & "$sys\pnputil.exe" /restart-device "$($d.InstanceId)"; $null = Wait-For { Test-Ok 'CAPR081D' } 30 } finally { Set-Start 4 } }
  foreach ($x in 'DEV_0824', 'DEV_0825', 'DEV_082C') { if (-not (Wait-For { Test-Ok $x } 60)) { throw "$x does not run." } }
  if (-not (Wait-For { @(Get-PnpDevice -Class AudioEndpoint -PresentOnly -ErrorAction SilentlyContinue).Count } 90)) { throw 'Windows lists no sound output.' }
  Write-Log 'The sound card is running.'
  $sp = "$dir\speaker\start-speaker.ps1"; if (Test-Path $sp) { & $sp -Auto } else { Write-Log 'The speaker amplifier stays off. Run start-speaker.ps1 from drivers\g30amp once to test it and switch it on.' }
  Start-Sleep 60; Remove-Item $mark -Force; Write-Log 'Windows is still running after 60 seconds, this start counts as good.'
} catch { Write-Log "Not started: $($_.Exception.Message)"; Remove-Item $mark -Force -ErrorAction SilentlyContinue }
