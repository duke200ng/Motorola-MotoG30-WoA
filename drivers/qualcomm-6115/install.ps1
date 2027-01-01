param([string]$Drivers = "$PSScriptRoot\out", [string]$Original, [string]$Firmware = "$PSScriptRoot\firmware", [switch]$EveryStart, [switch]$Undo)
$ErrorActionPreference = 'Stop'; $sys = "$env:windir\System32"; $dir = "$env:ProgramFiles\g30-drivers"; $before = "$dir\before.json"; $task = 'g30 driver start'
$core = 'qcsmmu6115', 'qciommu6115', 'QcTrEE6115', 'qcdx6115'; $modem = 'qcgpio6115', 'cappil', 'capglink', 'cappdsr', 'caprfs', 'capgsi', 'capipa', 'capmbb', 'capwlan'; $sound = 'capadsp', 'capadcm', 'capaudd', 'capaudmini'
$packages = $core + $modem + $sound + 'capmodem'; $stock = @('qcscm7180'); $stockModem = 'qcrpen', 'qcipcrouter7180', 'QcTftpKmdf'
if (-not [Environment]::Is64BitProcess) { throw 'Start this with 64-bit PowerShell.' }
if (-not ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) { throw 'Start this as administrator.' }
$hk = [Microsoft.Win32.RegistryKey]::OpenBaseKey('LocalMachine', 'Registry64')
function Get-Oem([string]$name) { foreach ($f in Get-ChildItem "$env:windir\INF\oem*.inf") { if ((Get-Content $f.FullName -TotalCount 80) -match "^\s*CatalogFile\S*\s*=\s*$name\.cat") { $f.Name } } }
function Set-Value($k, $n, $v) { $r = $hk.CreateSubKey($k); if ($null -eq $v) { $r.DeleteValue($n, $false) } else { $r.SetValue($n, [int]$v, 'DWord') }; $r.Flush(); $r.Close() }
if ($Undo) {
  Unregister-ScheduledTask -TaskName $task -Confirm:$false -ErrorAction SilentlyContinue
  foreach ($n in 'g30spk', 'g30spkq') { if ($hk.OpenSubKey("SYSTEM\CurrentControlSet\Services\$n")) { $null = & "$sys\sc.exe" stop $n; $null = & "$sys\sc.exe" delete $n; Start-Sleep 1 }; Remove-Item "$sys\drivers\$n.sys" -Force -ErrorAction SilentlyContinue }
  if (Test-Path "$dir\speaker") { Remove-Item "$dir\speaker" -Recurse -Force }
  foreach ($p in $packages[($packages.Count - 1)..0]) { foreach ($i in @(Get-Oem $p)) { $null = & "$sys\pnputil.exe" /delete-driver $i /uninstall /force; "$p removed, exit $LASTEXITCODE" } }
  if (Test-Path "$dir\rfs") { Remove-Item "$dir\rfs" -Recurse -Force }
  foreach ($f in 'modem-files-done.txt', 'starting-modem.txt', 'starting-sound.txt') { Remove-Item "$dir\$f" -Force -ErrorAction SilentlyContinue }
  $left = "$sys\drivers\DriverData\Qualcomm\TFTP\rfs"; if (Test-Path $left) { "The modem's own files stay in $left. They are private to this phone." }
  if (Test-Path $before) { $old = Get-Content $before -Raw | ConvertFrom-Json; foreach ($s in $old) { Set-Value $s.key $s.name $s.value } }
  'Undone. Shut down and start again.'; return
}
if (-not $hk.OpenSubKey('SYSTEM\CurrentControlSet\Enum\ACPI\CAPRA610')) { throw 'No moto g30 GPU device (CAPRA610) here. Nothing was changed.' }
if ("$($hk.OpenSubKey('SYSTEM\CurrentControlSet\Control').GetValue('SystemStartOptions'))" -notmatch 'TESTSIGNING') { throw 'Windows is not in test mode, so it would refuse these drivers. Run "bcdedit /set testsigning on", restart, then try again. Nothing was changed.' }
foreach ($p in 'qcsmmu7180', 'qciommu7180', 'QcTrEE7180', 'qcdx7180') { if (@(Get-Oem $p).Count) { throw "$p is already installed. Remove it first. Nothing was changed." } }
foreach ($p in 'qcremotefs7180', 'qcfirmware7180_EMMC', 'qcfirmware7180_UFS', 'qcspi7180') { if (@(Get-Oem $p).Count) { throw "$p is installed. Qualcomm's original writes to the phone's own storage or hangs it. Remove it first. Nothing was changed." } }
$hasModem = Test-Path "$Drivers\capmodem\capmodem.inf"; $hasSound = $hasModem -and (Test-Path "$Drivers\capadsp\capadsp.inf")
if ($hasModem) {
  foreach ($n in 'bootmodem_fs1', 'bootmodem_fs2', 'bootmodem_fsg', 'bootmodem_fsc') { if (-not (Test-Path "$Drivers\caprfs\$n")) { throw "caprfs has no $n. Nothing was changed." } }
  if (-not (Test-Path "$Firmware\rfs\readwrite\dhob.bin")) { throw "$Firmware\rfs is missing. Run get-firmware.ps1 first. Nothing was changed." }
}
$install = @($core); if ($hasModem) { $stock += $stockModem; $install += $modem; if ($hasSound) { $install += $sound }; $install += 'capmodem' } else { 'No modem package in the drivers folder: only the GPU drivers are installed.' }
$inf = New-Object Collections.Generic.List[string]
foreach ($p in $stock) { $f = $(if ($Original) { "$Original\$p\$p.inf" }); if ($f -and (Test-Path $f)) { $inf.Add($f) } elseif (-not @(Get-Oem $p).Count) { Write-Warning "$p is not installed and was not found. These drivers need Qualcomm's original $p." } }
foreach ($p in $install) { $f = "$Drivers\$p\$p.inf"; if (-not (Test-Path $f)) { throw "$f is missing. Run build.ps1 first. Nothing was changed." }; $inf.Add($f) }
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
foreach ($f in $inf) { $a = @('/add-driver', $f); if ($f -notlike '*\capwlan.inf') { $a += '/install' }; $null = & "$sys\pnputil.exe" $a; if ($LASTEXITCODE -notin 0, 259, 3010, 1641) { throw "$([IO.Path]::GetFileName($f)) was refused, exit $LASTEXITCODE" }; "$([IO.Path]::GetFileName($f)) installed" }
foreach ($s in 'QCDX', 'capsubsys', 'qcgsi', 'qcipa') { if ($hk.OpenSubKey("SYSTEM\CurrentControlSet\Services\$s")) { Set-Value "SYSTEM\CurrentControlSet\Services\$s" 'Start' 4 } }
foreach ($f in 'start-gpu.ps1', 'start-modem.ps1', 'start-sound.ps1') { Copy-Item "$PSScriptRoot\$f" $dir -Force }
if ($hasModem) {
  $null = New-Item -ItemType Directory -Force "$dir\rfs"; $null = & "$sys\icacls.exe" "$dir\rfs" /inheritance:r /grant:r '*S-1-5-18:(OI)(CI)F' '*S-1-5-32-544:(OI)(CI)F'; if ($LASTEXITCODE) { throw 'The modem folder could not be made private.' }
  $null = & "$sys\robocopy.exe" "$Firmware\rfs" "$dir\rfs" /E /R:1 /W:1 /NFL /NDL /NJH /NJS /NP; if ($LASTEXITCODE -ge 8) { throw "The modem files were not copied, robocopy $LASTEXITCODE" }
}
if ($EveryStart) {
  $c = "& '$dir\start-gpu.ps1'"; if ($hasModem) { $c += "; & '$dir\start-modem.ps1'" }; if ($hasSound) { $c += "; & '$dir\start-sound.ps1'" }
  $a = New-ScheduledTaskAction -Execute "$sys\WindowsPowerShell\v1.0\powershell.exe" -Argument "-NoProfile -NonInteractive -ExecutionPolicy Bypass -WindowStyle Hidden -Command `"$c`""
  $null = Register-ScheduledTask -TaskName $task -Action $a -Trigger (New-ScheduledTaskTrigger -AtStartup) -Settings (New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries) -Principal (New-ScheduledTaskPrincipal -UserId 'S-1-5-18' -LogonType ServiceAccount -RunLevel Highest) -Force
  'The drivers will start with Windows. A part whose start fails stays off from then on.'
}
'Done. Shut down and start again, then run start-gpu.ps1, start-modem.ps1 and start-sound.ps1 as administrator, unless you used -EveryStart.'
