$ErrorActionPreference = 'Stop'
$Src = $PSScriptRoot; $Out = "$PSScriptRoot\out"; New-Item -ItemType Directory -Force $Out | Out-Null
$Vc = 'C:\Program Files\Microsoft Visual Studio\18\Insiders\VC\Tools\MSVC\14.52.37025'; $Kit = "${env:ProgramFiles(x86)}\Windows Kits\10"; $Ver = '10.0.26100.0'
$Bin = "$Vc\bin\Hostx64\arm64"; $Log = "$Out\build.log"; "== $(Get-Date -Format s)" | Out-File $Log -Encoding utf8
function Invoke-Step($exe, $a) {
  $psi = New-Object Diagnostics.ProcessStartInfo $exe, ($a -join ' '); $psi.UseShellExecute = $false; $psi.RedirectStandardOutput = $true; $psi.RedirectStandardError = $true
  $psi.EnvironmentVariables['VSCMD_SKIP_SENDTELEMETRY'] = '1'; $p = [Diagnostics.Process]::Start($psi)
  $so = $p.StandardOutput.ReadToEndAsync(); $se = $p.StandardError.ReadToEndAsync(); $p.WaitForExit(); ($so.Result + $se.Result) | Out-File $Log -Append -Encoding utf8
  if ($p.ExitCode) { throw "$([IO.Path]::GetFileName($exe)) exit $($p.ExitCode)" }
}
try {
  $inc = "$Src", "$Kit\Include\$Ver\km", "$Kit\Include\$Ver\km\crt", "$Kit\Include\$Ver\shared", "$Kit\Include\$Ver\km\spb\1.1", "$Kit\Include\wdf\kmdf\1.15", "$Vc\include"
  $def = '_ARM64_', 'ARM64', '_WIN64', 'WINNT=1', 'NTDDI_VERSION=0x0A000005', 'WINVER=0x0A00', '_WIN32_WINNT=0x0A00', 'KMDF_VERSION_MAJOR=1', 'KMDF_VERSION_MINOR=15', 'SPBCX_VERSION_MAJOR=1', 'SPBCX_VERSION_MINOR=1', 'POOL_NX_OPTIN=1', 'DEPRECATE_DDK_FUNCTIONS=1'
  Invoke-Step "$Bin\cl.exe" (@('/c', '/nologo', '/kernel', '/O2', '/Oi', '/GF', '/Gy', '/GS', '/Zp8', '/W4', '/WX', '/Zc:wchar_t-', '/GR-', '/Zi', '/wd4201', '/wd4214', '/wd4324', "/Fd`"$Out\vc.pdb`"", "/Fo`"$Out\g30spi.obj`"") + ($def | % { "/D$_" }) + ($inc | % { "/I`"$_`"" }) + "`"$Src\g30spi.c`"")
  $km = "$Kit\Lib\$Ver\km\arm64"; $wdf = "$Kit\Lib\wdf\kmdf\arm64\1.15"
  Invoke-Step "$Bin\link.exe" (@('/nologo', '/DRIVER', '/SUBSYSTEM:NATIVE,10.00', '/ENTRY:FxDriverEntry', '/NODEFAULTLIB', '/MACHINE:ARM64', '/RELEASE', '/OPT:REF', '/OPT:ICF', '/INCREMENTAL:NO', '/SECTION:INIT,d', '/DEBUG', "/PDB:`"$Out\g30spi.pdb`"", "/OUT:`"$Out\g30spi.sys`"", "`"$Out\g30spi.obj`"") + ("$km\ntoskrnl.lib", "$km\hal.lib", "$km\BufferOverflowFastFailK.lib", "$km\ntstrsafe.lib", "$km\libcntpr.lib", "$km\spb\1.1\spbcxstubs.lib", "$wdf\WdfDriverEntry.lib", "$wdf\WdfLdr.lib" | % { "`"$_`"" }))
  "OK g30spi.sys $((Get-Item "$Out\g30spi.sys").Length) bytes sha $((Get-FileHash "$Out\g30spi.sys").Hash.Substring(0,16))"
} catch { "FAILED: $($_.Exception.Message)"; Select-String $Log -Pattern 'error|warning' | Select-Object -First 15 | % { $_.Line }; exit 1 }
