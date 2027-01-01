param([switch]$Quiet, [string]$Thumbprint)
$ErrorActionPreference = 'Stop'; $N = $(if ($Quiet) { 'g30spkq' } else { 'g30spk' })
$Src = $PSScriptRoot; $Out = "$Src\out"; $null = New-Item -ItemType Directory -Force $Out; $Log = "$Out\build-$N.log"; "== $(Get-Date -Format s)" | Out-File $Log -Encoding utf8
$Cl = Get-ChildItem "$env:ProgramFiles\Microsoft Visual Studio\*\*\VC\Tools\MSVC\*\bin\Hostx64\arm64\cl.exe" -ErrorAction SilentlyContinue | Sort-Object { [version]($_.FullName -replace '^.*\\MSVC\\([\d.]+)\\.*$', '$1') } | Select-Object -Last 1
if (-not $Cl) { throw 'No ARM64 C++ compiler. Install it with Visual Studio.' }
$Bin = $Cl.DirectoryName; $Vc = $Cl.FullName -replace '\\bin\\Hostx64\\arm64\\cl\.exe$', ''; $Kit = "${env:ProgramFiles(x86)}\Windows Kits\10"; $Ver = '10.0.26100.0'
if (-not (Test-Path "$Kit\Lib\$Ver\km\arm64\ntoskrnl.lib")) { throw "No Windows Driver Kit $Ver." }
$Name = 'CN=moto g30 unofficial drivers (test)'
$Cert = $(if ($Thumbprint) { Get-Item "Cert:\CurrentUser\My\$Thumbprint" } else { Get-ChildItem Cert:\CurrentUser\My | Where-Object { $_.Subject -eq $Name -and $_.HasPrivateKey -and $_.NotAfter -gt (Get-Date).AddMonths(1) } | Select-Object -First 1 })
if (-not $Cert) { throw 'No test certificate. Run ..\qualcomm-6115\build.ps1 first, it makes one.' }
function Invoke-Step($exe, $a) {
  $psi = New-Object Diagnostics.ProcessStartInfo $exe, ($a -join ' '); $psi.UseShellExecute = $false; $psi.RedirectStandardOutput = $true; $psi.RedirectStandardError = $true
  $psi.EnvironmentVariables['VSCMD_SKIP_SENDTELEMETRY'] = '1'; $p = [Diagnostics.Process]::Start($psi)
  $so = $p.StandardOutput.ReadToEndAsync(); $se = $p.StandardError.ReadToEndAsync(); $p.WaitForExit(); ($so.Result + $se.Result) | Out-File $Log -Append -Encoding utf8
  if ($p.ExitCode) { throw "$([IO.Path]::GetFileName($exe)) exit $($p.ExitCode)" }
}
try {
  $inc = "$Src", "$Kit\Include\$Ver\km", "$Kit\Include\$Ver\km\crt", "$Kit\Include\$Ver\shared", "$Vc\include"
  $def = $(if ($Quiet) { 'G30QUIET' } else { 'G30LOUD' }), '_ARM64_', 'ARM64', '_WIN64', 'WINNT=1', 'NTDDI_VERSION=0x0A00000C', 'WINVER=0x0A00', '_WIN32_WINNT=0x0A00', 'POOL_NX_OPTIN=1', 'DEPRECATE_DDK_FUNCTIONS=1'
  Invoke-Step "$Bin\cl.exe" (@('/c', '/nologo', '/kernel', '/O2', '/Oi', '/GF', '/Gy', '/GS', '/Zp8', '/W4', '/WX', '/Zc:wchar_t-', '/GR-', '/Zi', '/wd4201', '/wd4214', '/wd4324', "/Fd`"$Out\vc-$N.pdb`"", "/Fo`"$Out\$N.obj`"") + ($def | % { "/D$_" }) + ($inc | % { "/I`"$_`"" }) + "`"$Src\g30spk.c`"")
  $km = "$Kit\Lib\$Ver\km\arm64"
  Invoke-Step "$Bin\link.exe" (@('/nologo', '/DRIVER', '/SUBSYSTEM:NATIVE,10.00', '/ENTRY:GsDriverEntry', '/NODEFAULTLIB', '/MACHINE:ARM64', '/RELEASE', '/OPT:REF', '/OPT:ICF', '/INCREMENTAL:NO', '/SECTION:INIT,d', '/DEBUG', "/PDB:`"$Out\$N.pdb`"", "/OUT:`"$Out\$N.sys`"", "`"$Out\$N.obj`"") + ("$km\ntoskrnl.lib", "$km\hal.lib", "$km\BufferOverflowFastFailK.lib", "$km\ntstrsafe.lib", "$km\libcntpr.lib", "$km\wdmsec.lib" | % { "`"$_`"" }))
  Invoke-Step "$Kit\bin\$Ver\x64\signtool.exe" @('sign', '/q', '/s', 'My', '/sha1', $Cert.Thumbprint, '/fd', 'sha256', "`"$Out\$N.sys`"")
  "OK $N.sys $((Get-Item "$Out\$N.sys").Length) bytes"
} catch { "FAILED: $($_.Exception.Message)"; Select-String $Log -Pattern 'error|warning' | Select-Object -First 15 | % { $_.Line }; exit 1 }
