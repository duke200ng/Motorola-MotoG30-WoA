param([string]$Firmware = "$PSScriptRoot\firmware\djn1_nt36525c_novatek_ts_fw.bin", [string]$Out = "$PSScriptRoot\out", [string]$Thumbprint)
$ErrorActionPreference = 'Stop'; $Src = $PSScriptRoot; $Spi = "$PSScriptRoot\..\g30spi"; $fw = 'djn1_nt36525c_novatek_ts_fw.bin'
if (-not (Test-Path -LiteralPath $Firmware)) { throw "$Firmware is missing. Run get-touch-firmware.ps1 first." }
$Kit = "${env:ProgramFiles(x86)}\Windows Kits\10"; $Ver = '10.0.26100.0'; $KBin = "$Kit\bin\$Ver\x64"
$Cl = Get-ChildItem "$env:ProgramFiles\Microsoft Visual Studio\*\*\VC\Tools\MSVC\*\bin\Hostx64\arm64\cl.exe" -ErrorAction SilentlyContinue | Sort-Object { [version]($_.FullName -replace '^.*\\MSVC\\([\d.]+)\\.*$', '$1') } | Select-Object -Last 1
if (-not $Cl) { throw 'The ARM64 C++ compiler was not found. Install it with the Visual Studio Installer.' }
$Bin = $Cl.DirectoryName; $Vc = (Resolve-Path "$Bin\..\..\..").Path
if (Test-Path $Out) { Remove-Item $Out -Recurse -Force }
$Obj = "$Out\obj"; $null = New-Item -ItemType Directory -Force $Obj, "$Out\nt36525", "$Out\g30spi"; $Log = "$Out\build.log"; "== $(Get-Date -Format s)" | Out-File $Log -Encoding utf8
function Invoke-Step($exe, $a) {
  $psi = New-Object Diagnostics.ProcessStartInfo $exe, ($a -join ' '); $psi.UseShellExecute = $false; $psi.RedirectStandardOutput = $true; $psi.RedirectStandardError = $true
  $psi.EnvironmentVariables['VSCMD_SKIP_SENDTELEMETRY'] = '1'; $p = [Diagnostics.Process]::Start($psi)
  $so = $p.StandardOutput.ReadToEndAsync(); $se = $p.StandardError.ReadToEndAsync(); $p.WaitForExit(); ($so.Result + $se.Result) | Out-File $Log -Append -Encoding utf8
  if ($p.ExitCode) { throw "$([IO.Path]::GetFileName($exe)) exit $($p.ExitCode)" }
}
function Save-Package([string]$name, [string[]]$files) {
  $dst = "$Out\$name"; $sign = @('sign', '/q', '/s', 'My', '/sha1', $cert.Thumbprint, '/fd', 'sha256'); Invoke-Step "$KBin\signtool.exe" ($sign + "`"$dst\$name.sys`"")
  $cdf = "[CatalogHeader]`r`nName=$name.cat`r`nResultDir=$dst`r`nPublicVersion=0x0000001`r`nCatalogVersion=2`r`nHashAlgorithms=SHA256`r`nCATATTR1=0x10010001:OSAttr:2:10.0`r`n`r`n[CatalogFiles]`r`n"
  foreach ($f in $files) { $cdf += "<hash>$f=$dst\$f`r`n" }
  [IO.File]::WriteAllText("$Obj\$name.cdf", $cdf); Invoke-Step "$KBin\makecat.exe" @("`"$Obj\$name.cdf`""); Invoke-Step "$KBin\signtool.exe" ($sign + "`"$dst\$name.cat`"")
}
try {
  $srcs = Get-ChildItem "$Src\src" -Recurse -Filter *.c | ForEach-Object { $_.FullName }
  $inc = "$Src\Include", "$Src\Include\nt36675", $Obj, "$Kit\Include\$Ver\km", "$Kit\Include\$Ver\km\crt", "$Kit\Include\$Ver\shared", "$Kit\Include\wdf\kmdf\1.15", "$Vc\include"
  foreach ($c in $srcs) { Invoke-Step "$KBin\tracewpp.exe" @('-km', '-gen:{km-WdfDefault.tpl}*.tmh', "-cfgdir:`"$Kit\bin\$Ver\WppConfig\Rev1`"", "-scan:`"$Src\Include\trace.h`"", "-odir:`"$Obj`"", "`"$c`"") }
  $def = '_ARM64_', 'ARM64', '_WIN64', '_USE_DECLSPECS_FOR_SAL=1', 'STD_CALL', 'DEPRECATE_DDK_FUNCTIONS=1', 'MSC_NOOPT', 'WINNT=1', 'NTDDI_VERSION=0x0A00000C', 'WINVER=0x0A00', 'KMDF_VERSION_MAJOR=1', 'KMDF_VERSION_MINOR=15', 'POOL_NX_OPTIN=1', 'DRIVER', '_WIN32_WINNT=0x602', '_WINNT_', '_SAMPLE_DESCRIPTOR_', 'WPP_RECORDER_FILTERED_ENABLED=0'
  $flags = @('/c', '/nologo', '/kernel', '/O2', '/Oi', '/GF', '/Gy', '/GS', '/Zp8', '/W3', '/Zc:wchar_t-', '/Zc:inline', '/GR-', '/Zi', "/Fd`"$Obj\vc.pdb`"", "/Fo`"$Obj\\`"", '/wd4005', '/wd4201', '/wd4214') + ($def | ForEach-Object { "/D$_" }) + ($inc | ForEach-Object { "/I`"$_`"" })
  foreach ($c in $srcs) { Invoke-Step "$Bin\cl.exe" ($flags + "`"$c`"") }
  Invoke-Step "$KBin\rc.exe" @('/nologo', "/i`"$Src\Include`"", "/i`"$Kit\Include\$Ver\km`"", "/i`"$Kit\Include\$Ver\shared`"", "/i`"$Kit\Include\$Ver\um`"", '/DDRIVER', '/D_WINNT_', "/fo`"$Obj\Resource.res`"", "`"$Src\src\Resource.rc`"")
  $km = "$Kit\Lib\$Ver\km\arm64"; $wdf = "$Kit\Lib\wdf\kmdf\arm64\1.15"
  $libs = "$km\ntoskrnl.lib", "$km\hal.lib", "$km\wmilib.lib", "$km\BufferOverflowFastFailK.lib", "$km\HidClass.lib", "$km\WppRecorder.lib", "$km\ntstrsafe.lib", "$km\libcntpr.lib", "$wdf\WdfDriverEntry.lib", "$wdf\WdfLdr.lib"
  Invoke-Step "$Bin\link.exe" (@('/nologo', '/DRIVER', '/SUBSYSTEM:NATIVE,10.00', '/ENTRY:FxDriverEntry', '/NODEFAULTLIB', '/MACHINE:ARM64', '/RELEASE', '/OPT:REF', '/OPT:ICF', '/INCREMENTAL:NO', '/SECTION:INIT,d', '/MERGE:_TEXT=.text', '/MERGE:_PAGE=PAGE', '/DEBUG', "/PDB:`"$Obj\nt36525.pdb`"", '/PDBALTPATH:nt36525.pdb', "/OUT:`"$Out\nt36525\nt36525.sys`"", "`"$Obj\Resource.res`"") + (Get-ChildItem $Obj -Filter *.obj | ForEach-Object { "`"$($_.FullName)`"" }) + ($libs | ForEach-Object { "`"$_`"" }))
  & powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$Spi\build-g30spi.ps1" | Out-File $Log -Append -Encoding utf8; if ($LASTEXITCODE) { throw 'g30spi did not build' }
  Copy-Item "$Spi\out\g30spi.sys", "$Spi\g30spi.inf" "$Out\g30spi"; Copy-Item "$Src\src\nt36525.inf" "$Out\nt36525"; Copy-Item -LiteralPath $Firmware "$Out\nt36525\$fw"
  $subject = 'CN=moto g30 unofficial drivers (test)'
  $cert = $(if ($Thumbprint) { Get-Item "Cert:\CurrentUser\My\$Thumbprint" } else { Get-ChildItem Cert:\CurrentUser\My | Where-Object { $_.Subject -eq $subject -and $_.HasPrivateKey -and $_.NotAfter -gt (Get-Date).AddMonths(1) } | Select-Object -First 1 })
  if (-not $cert) { $cert = New-SelfSignedCertificate -Type CodeSigningCert -Subject $subject -CertStoreLocation Cert:\CurrentUser\My -NotAfter (Get-Date).AddYears(10) }
  Save-Package 'g30spi' @('g30spi.sys', 'g30spi.inf'); Save-Package 'nt36525' @('nt36525.sys', 'nt36525.inf', $fw); $null = Export-Certificate -Cert $cert -FilePath "$Out\g30-test.cer"
  "OK $Out"
} catch { "FAILED: $($_.Exception.Message)"; Select-String $Log -Pattern 'error' | Select-Object -First 12 | ForEach-Object { $_.Line }; exit 1 }
