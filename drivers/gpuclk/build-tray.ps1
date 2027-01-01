$ErrorActionPreference = 'Stop'; $Out = "$PSScriptRoot\out"; $Vc = 'C:\Program Files\Microsoft Visual Studio\18\Insiders\VC\Tools\MSVC\14.52.37025'; $Kit = "${env:ProgramFiles(x86)}\Windows Kits\10"; $V = '10.0.26100.0'
$env:VSCMD_SKIP_SENDTELEMETRY = '1'; $env:INCLUDE = "$Vc\include;$Kit\Include\$V\ucrt;$Kit\Include\$V\um;$Kit\Include\$V\shared"
foreach ($a in 'arm64', 'x64') {
  $env:LIB = "$Vc\lib\$a;$Kit\Lib\$V\ucrt\$a;$Kit\Lib\$V\um\$a"; $n = if ($a -eq 'arm64') { 'g30tray' } else { 'g30tray-x64' }
  & "$Vc\bin\Hostx64\$a\cl.exe" /nologo /O2 /MT /W4 /WX /utf-8 "/Fo$Out\$n.obj" "/Fe$Out\$n.exe" "$PSScriptRoot\g30tray.c" /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib shell32.lib advapi32.lib | Out-File "$Out\tray.log" -Append -Encoding utf8
  if ($LASTEXITCODE) { "FAILED $a"; Get-Content "$Out\tray.log" | Select-String 'error|warning' | Select-Object -Last 12; exit 1 }; "OK $n.exe $((Get-Item "$Out\$n.exe").Length)"
}
