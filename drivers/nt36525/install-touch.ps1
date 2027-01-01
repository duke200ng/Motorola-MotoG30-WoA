param([string]$Drivers = "$PSScriptRoot\out", [switch]$Undo)
$ErrorActionPreference = 'Stop'; $sys = "$env:windir\System32"; $packages = 'g30spi', 'nt36525'
if (-not [Environment]::Is64BitProcess) { throw 'Start this with 64-bit PowerShell.' }
if (-not ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) { throw 'Start this as administrator.' }
function Get-Oem([string]$name) { foreach ($f in Get-ChildItem "$env:windir\INF\oem*.inf") { if ((Get-Content $f.FullName -TotalCount 80) -match "^\s*CatalogFile\S*\s*=\s*$name\.cat") { $f.Name } } }
if ($Undo) {
  foreach ($p in $packages[1..0]) { foreach ($i in @(Get-Oem $p)) { $null = & "$sys\pnputil.exe" /delete-driver $i /uninstall /force; "$p removed, exit $LASTEXITCODE" } }
  'Undone. Shut down and start again.'; return
}
$hk = [Microsoft.Win32.RegistryKey]::OpenBaseKey('LocalMachine', 'Registry64')
foreach ($d in 'CAPR0A88', 'NTTS6525') { if (-not $hk.OpenSubKey("SYSTEM\CurrentControlSet\Enum\ACPI\$d")) { throw "No moto g30 touch device ($d) here. Nothing was changed." } }
if ("$($hk.OpenSubKey('SYSTEM\CurrentControlSet\Control').GetValue('SystemStartOptions'))" -notmatch 'TESTSIGNING') { throw 'Windows is not in test mode. Run "bcdedit /set testsigning on", restart, then try again. Nothing was changed.' }
if (@(Get-Oem 'qcspi7180').Count) { throw 'qcspi7180 is installed. It freezes this phone. Remove it first. Nothing was changed.' }
if (-not (@(Get-Oem 'qcgpio6115').Count + @(Get-Oem 'qcgpio7180').Count + @(Get-Oem 'qcgpio').Count)) { throw 'The GPIO driver is missing. Run install.ps1 from qualcomm-6115 first. Nothing was changed.' }
foreach ($p in $packages) { foreach ($x in 'inf', 'sys', 'cat') { if (-not (Test-Path "$Drivers\$p\$p.$x")) { throw "$Drivers\$p\$p.$x is missing. Run build-nt36525.ps1 first. Nothing was changed." } } }
$cer = New-Object Security.Cryptography.X509Certificates.X509Certificate2 "$Drivers\g30-test.cer"
if (-not (Test-Path "Cert:\LocalMachine\Root\$($cer.Thumbprint)") -or -not (Test-Path "Cert:\LocalMachine\TrustedPublisher\$($cer.Thumbprint)")) {
  Write-Host 'This makes Windows trust your own test certificate for drivers. Anyone who has its private key could sign drivers for this phone.'
  if ((Read-Host 'Type YES to go on') -cne 'YES') { throw 'Stopped. Nothing was changed.' }
  foreach ($s in 'Root', 'TrustedPublisher') { $null = Import-Certificate -FilePath "$Drivers\g30-test.cer" -CertStoreLocation "Cert:\LocalMachine\$s" }
}
foreach ($p in $packages) { $null = & "$sys\pnputil.exe" /add-driver "$Drivers\$p\$p.inf" /install; if ($LASTEXITCODE -notin 0, 259, 3010) { throw "$p was not installed, exit $LASTEXITCODE" }; "$p installed" }
'Done. If touch does not react, shut down and start again.'
