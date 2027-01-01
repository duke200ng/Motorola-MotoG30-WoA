param([string]$Drivers = "$PSScriptRoot\out", [string]$Original, [switch]$EveryStart, [switch]$Undo)
$ErrorActionPreference = 'Stop'; $sys = "$env:windir\System32"; $dir = "$env:ProgramFiles\g30-drivers"; $before = "$dir\before.json"; $task = 'g30 GPU start'
$packages = 'qcsmmu6115', 'qciommu6115', 'QcTrEE6115', 'qcdx6115'; $stock = @('qcscm7180')
if (-not [Environment]::Is64BitProcess) { throw 'Start this with 64-bit PowerShell.' }
if (-not ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) { throw 'Start this as administrator.' }
$hk = [Microsoft.Win32.RegistryKey]::OpenBaseKey('LocalMachine', 'Registry64')
function Get-Oem([string]$name) { foreach ($f in Get-ChildItem "$env:windir\INF\oem*.inf") { if ((Get-Content $f.FullName -TotalCount 80) -match "^\s*CatalogFile\S*\s*=\s*$name\.cat") { $f.Name } } }
function Set-Value($k, $n, $v) { $r = $hk.CreateSubKey($k); if ($null -eq $v) { $r.DeleteValue($n, $false) } else { $r.SetValue($n, [int]$v, 'DWord') }; $r.Flush(); $r.Close() }
if ($Undo) {
  Unregister-ScheduledTask -TaskName $task -Confirm:$false -ErrorAction SilentlyContinue
  foreach ($p in $packages[3..0]) { foreach ($i in @(Get-Oem $p)) { $null = & "$sys\pnputil.exe" /delete-driver $i /uninstall /force; "$p removed, exit $LASTEXITCODE" } }
  if (Test-Path $before) { $old = Get-Content $before -Raw | ConvertFrom-Json; foreach ($s in $old) { Set-Value $s.key $s.name $s.value } }
  'Undone. Shut down and start again.'; return
}
if (-not $hk.OpenSubKey('SYSTEM\CurrentControlSet\Enum\ACPI\CAPRA610')) { throw 'No moto g30 GPU device (CAPRA610) here. Nothing was changed.' }
if ("$($hk.OpenSubKey('SYSTEM\CurrentControlSet\Control').GetValue('SystemStartOptions'))" -notmatch 'TESTSIGNING') { throw 'Windows is not in test mode, so it would refuse these drivers. Run "bcdedit /set testsigning on", restart, then try again. Nothing was changed.' }
foreach ($p in 'qcsmmu7180', 'qciommu7180', 'QcTrEE7180', 'qcdx7180') { if (@(Get-Oem $p).Count) { throw "$p is already installed. Remove it first. Nothing was changed." } }
$inf = New-Object Collections.Generic.List[string]
foreach ($p in $stock) { $f = $(if ($Original) { "$Original\$p\$p.inf" }); if ($f -and (Test-Path $f)) { $inf.Add($f) } elseif (-not @(Get-Oem $p).Count) { Write-Warning "$p is not installed and was not found. The GPU needs Qualcomm's original $p." } }
foreach ($p in $packages) { $f = "$Drivers\$p\$p.inf"; if (-not (Test-Path $f)) { throw "$f is missing. Run build.ps1 first. Nothing was changed." }; $inf.Add($f) }
$cer = "$Drivers\g30-test.cer"; $null = New-Object Security.Cryptography.X509Certificates.X509Certificate2 $cer
Write-Host 'This makes Windows trust your own test certificate for drivers. Anyone who has its private key could sign drivers for this phone.'
if ((Read-Host 'Type YES to go on') -cne 'YES') { throw 'Stopped. Nothing was changed.' }
$null = New-Item -ItemType Directory -Force $dir; $settings = Get-Content "$PSScriptRoot\settings.json" -Raw | ConvertFrom-Json
if (-not (Test-Path $before)) {
  $old = foreach ($s in $settings) { $v = $null; $k = $hk.OpenSubKey($s.key); if ($k) { $v = $k.GetValue($s.name) }; [pscustomobject]@{ key = $s.key; name = $s.name; value = $v } }
  [IO.File]::WriteAllText($before, (ConvertTo-Json @($old)))
}
foreach ($s in $settings) { Set-Value $s.key $s.name $s.value }; "$(@($settings).Count) settings written"
foreach ($s in 'Root', 'TrustedPublisher') { $null = Import-Certificate -FilePath $cer -CertStoreLocation "Cert:\LocalMachine\$s" }
foreach ($f in $inf) { $null = & "$sys\pnputil.exe" /add-driver $f /install; if ($LASTEXITCODE -notin 0, 259, 3010, 1641) { throw "$([IO.Path]::GetFileName($f)) was refused, exit $LASTEXITCODE" }; "$([IO.Path]::GetFileName($f)) installed" }
Copy-Item "$PSScriptRoot\start-gpu.ps1" $dir -Force
if ($EveryStart) {
  $a = New-ScheduledTaskAction -Execute "$sys\WindowsPowerShell\v1.0\powershell.exe" -Argument "-NoProfile -NonInteractive -ExecutionPolicy Bypass -WindowStyle Hidden -File `"$dir\start-gpu.ps1`""
  $null = Register-ScheduledTask -TaskName $task -Action $a -Trigger (New-ScheduledTaskTrigger -AtStartup) -Settings (New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries) -Principal (New-ScheduledTaskPrincipal -UserId 'S-1-5-18' -LogonType ServiceAccount -RunLevel Highest) -Force
  'The GPU will start with Windows. A start that fails switches this off.'
}
'Done. Shut down and start again, then run start-gpu.ps1 as administrator, unless you used -EveryStart.'
