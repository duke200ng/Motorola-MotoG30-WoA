param([switch]$Retry)
$ErrorActionPreference = 'Stop'; $sys = "$env:windir\System32"; $dir = "$env:ProgramFiles\g30-drivers"; $mark = "$dir\starting.txt"; $log = "$dir\start-gpu.log"
function Write-Log([string]$t) { $l = "$(Get-Date -Format s) $t"; Write-Host $l; $f = New-Object IO.FileStream($log, 'Append', 'Write', 'ReadWrite', 4096, 'WriteThrough'); $b = [Text.Encoding]::UTF8.GetBytes("$l`r`n"); $f.Write($b, 0, $b.Length); $f.Flush($true); $f.Close() }
function Wait-For([scriptblock]$t, [int]$s) { $e = (Get-Date).AddSeconds($s); while (-not (& $t)) { if ((Get-Date) -gt $e) { return $false }; Start-Sleep -Milliseconds 300 }; $true }
function Set-Start([int]$n) { $k = [Microsoft.Win32.Registry]::LocalMachine.OpenSubKey('SYSTEM\CurrentControlSet\Services\QCDX', $true); $k.SetValue('Start', $n, 'DWord'); $k.Flush(); $k.Close() }
function Test-Running { [bool]((& "$sys\sc.exe" query QCDX) -match ':\s+4\s') }
if ($Retry) { Remove-Item $mark -Force -ErrorAction SilentlyContinue }
if (Test-Path $mark) { Write-Log 'The last start did not finish, so the GPU stays off. Run start-gpu.ps1 -Retry to try again.'; return }
if (Test-Running) { Write-Log 'The driver is already running.'; return }
$need = 'ACPI\QCOM0809\0', 'ACPI\QCOM0809\1', 'ACPI\QCOM089B\0', 'ACPI\QCOM089B\1'
if (-not (Wait-For { -not @($need | Where-Object { (Get-PnpDevice -InstanceId $_ -ErrorAction SilentlyContinue).Status -ne 'OK' }) } 60)) { Write-Log 'An SMMU or IOMMU device is not running. GPU not started.'; return }
$gpu = Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object InstanceId -like 'ACPI\CAPRA610\*' | Select-Object -First 1
if (-not $gpu) { Write-Log 'No GPU device found.'; return }
if (-not (Wait-For { (Get-PnpDeviceProperty -InstanceId $gpu.InstanceId -KeyName DEVPKEY_Device_Service -ErrorAction SilentlyContinue).Data -eq 'QCDX' } 240)) { Write-Log 'The GPU driver is not installed on the device.'; return }
Write-Log 'Starting the GPU.'; [IO.File]::WriteAllText($mark, 'starting'); Write-VolumeCache $env:SystemDrive[0]
try { Set-Start 3; $p = Start-Process "$sys\pnputil.exe" -ArgumentList '/restart-device', "`"$($gpu.InstanceId)`"" -PassThru -WindowStyle Hidden; $ok = Wait-For { Test-Running } 15 } finally { Set-Start 4 }
$null = $p.WaitForExit(60000); Start-Sleep 3; $g = Get-PnpDevice -InstanceId $gpu.InstanceId
if ($ok -and $g.Status -eq 'OK') { Remove-Item $mark -Force; Write-Log 'The GPU is running.' } else { Write-Log "The GPU did not start: loaded $ok, status $($g.Status), problem $([int]$g.Problem)." }
