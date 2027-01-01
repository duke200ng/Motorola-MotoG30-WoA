param([switch]$Off, [switch]$Auto)
if (-not [Environment]::Is64BitProcess) { throw 'Start this with 64-bit PowerShell.' }
if (-not ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) { throw 'Start this as administrator.' }
$sys = "$env:windir\System32"; $src = $(if (Test-Path "$PSScriptRoot\out\g30spk.sys") { "$PSScriptRoot\out" } else { $PSScriptRoot }); $work = "$env:ProgramFiles\g30-drivers\speaker"; $out = "$work\speaker.log"; $stage = "$work\speaker-stage.txt"; $pass = "$work\speaker-ok.txt"; $bad = "$work\speaker-crashed.txt"
$reg = 'HKLM:\SYSTEM\CurrentControlSet\Services'; $drvdir = "$sys\drivers"; $tone = "$PSScriptRoot\playtone.ps1"; $sha = @{}
$dumps = "$([Environment]::ExpandEnvironmentVariables("$((Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Control\CrashControl').DumpFile)"))", "$env:windir\*.dmp", "$env:windir\Minidump\*.dmp"
function Say([string]$t) { Write-Host $t; try { $f = New-Object IO.FileStream($out, 'Append', 'Write', 'ReadWrite', 4096, 'WriteThrough'); try { $b = [Text.Encoding]::UTF8.GetBytes("$t`r`n"); $f.Write($b, 0, $b.Length); $f.Flush($true) } finally { $f.Close() } } catch { } }
function Set-Stage([string]$n) { $f = New-Object IO.FileStream($stage, 'Create', 'Write', 'Read', 4096, 'WriteThrough'); try { $b = [Text.Encoding]::ASCII.GetBytes($n); $f.Write($b, 0, $b.Length); $f.Flush($true) } finally { $f.Close() } }
function Get-Audio { Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object { $_.InstanceId -match 'VEN_CAPR&DEV_(0824|0825|082C)|CAPR081D' } }
function Ask([string]$q, [string]$ok) { while ($true) { $a = "$(Read-Host $q)".Trim().ToLower(); if ($a.Length -and $ok.Contains($a.Substring(0, 1))) { return $a.Substring(0, 1) } } }
$why = 'nothing', 'sound pins busy or stuck', 'chip not reached or another ID', 'chip not at its power-on values', 'a limit did not take its value', 'the chip reported a fault', 'a setting was changed by something else', 'bus error', 'the safety timer had to switch off', 'the reset pin did not stop the chip', 'something was not put back', 'safety help refused by Windows'
$names = 'idle, waits for sound', 'starting', 'stream open, waits for the clock', 'PLAYING', 'pause after a fault', 'GIVEN UP after 3 faults, off until it is started again', 'ended'
function Get-Live([string]$n) { for ($i = 0; $i -lt 5; $i++) { try { $b = [byte[]](Get-ItemProperty "$reg\$n\Live" -ErrorAction Stop).Report; if ($b.Length -eq 160) { return ,@(for ($k = 0; $k -lt 40; $k++) { [BitConverter]::ToUInt32($b, 4 * $k) }) } } catch { }; Start-Sleep -Milliseconds 100 }; return $null }
function Show-Live($v) {
  if ($null -eq $v) { Say '   no report'; return }
  Say ('   state: {0}; streams {1}, sound switched on {2} times, {3:0.0} s in all, first sound after {4} ms' -f $names[$v[1]], $v[2], $v[3], ($v[12] / 1000), [math]::Round($v[30] / 1000))
  Say ('   faults {0}{1}, bus errors {2}, safety timer {3}, reset pin failed {4}, lock missed {5}, pins busy {6} (register {7:X}, own values found {8})' -f $v[4], $(if ($v[4]) { ' (last: {0}; status {1:X4}, changed {2:X6})' -f $why[$v[6]], $v[7], $v[8] }), $v[20], $v[9], $v[21], $v[29], $v[28], $v[25], $v[36])
  Say ('   {0} looks at the chip, longest gap {1} ms, {2} settings watched, volume register {3:X4}, status bits seen {4:X4}, notes {5:X4}, chip up to {6} degrees, battery at least {7:0.00} V' -f $v[11], [math]::Round($v[13] / 1000), $v[14], $v[16], $v[10], $v[33], $v[31], ($v[32] * 6.025 / 1023))
}
function Stop-Drv([string]$n) { $null = & "$sys\sc.exe" stop $n; $v = Get-Live $n; $null = & "$sys\sc.exe" delete $n; for ($i = 0; $i -lt 10 -and (Test-Path "$drvdir\$n.sys"); $i++) { Remove-Item "$drvdir\$n.sys" -Force -Confirm:$false -ErrorAction SilentlyContinue; if (Test-Path "$drvdir\$n.sys") { Start-Sleep -Milliseconds 300 } }; return ,$v }
function Start-Drv([string]$n) {
  Copy-Item "$src\$n.sys" "$drvdir\$n.sys" -Force; $null = & "$sys\sc.exe" create $n type= kernel start= demand error= normal binPath= "System32\drivers\$n.sys"
  if ($LASTEXITCODE) { Remove-Item $stage -Force -ErrorAction SilentlyContinue; throw "driver not registered, error $LASTEXITCODE" }
  $null = & "$sys\sc.exe" start $n; $e = $LASTEXITCODE
  if ($e) { $null = Stop-Drv $n; Remove-Item $stage -Force -ErrorAction SilentlyContinue; throw $(if ($e -eq 50) { 'not the firmware of this project, nothing touched' } elseif ($e -eq 1306) { 'capadcm is loaded, but it is not the version this driver knows' } elseif ($e -in 2, 1168) { 'capadcm is not loaded, error ' + $e + '. Run start-sound.ps1 first' } else { "driver did not start, error $e" }) }
}
function Test-Running([string]$n) { "$(& "$sys\sc.exe" query $n)" -match 'RUNNING' }
function Start-Tone([int]$db, [int]$sec) {
  $tmp = "$work\speaker-play.txt"; $p = Start-Process "$sys\WindowsPowerShell\v1.0\powershell.exe" -ArgumentList "-NoProfile -ExecutionPolicy Bypass -File `"$tone`" -Seconds $sec -Db $db" -RedirectStandardOutput $tmp -NoNewWindow -PassThru; $null = $p.Handle
  if (-not $p.WaitForExit(30000)) { try { $p.Kill() } catch { } }
  foreach ($l in @(Get-Content $tmp -ErrorAction SilentlyContinue)) { if ("$l" -match 'Windows volume|speed|error|failed') { Say $l } }
}
$null = New-Item -ItemType Directory -Force $work
Say "== speaker$(if ($Off) { ' off' }) $(Get-Date -Format s), Windows started $((Get-CimInstance Win32_OperatingSystem).LastBootUpTime.ToString('s'))"
$end = 'OFF'
try {
  if ($Off) {
    foreach ($n in 'g30spk', 'g30spkq') { if (Test-Path "$reg\$n") { Show-Live (Stop-Drv $n) } }
    Remove-Item $stage -Force -ErrorAction SilentlyContinue; throw 'switched off by you'
  }
  if ((Test-Path "$reg\g30spk") -and (Test-Running 'g30spk')) { Show-Live (Get-Live 'g30spk'); $end = 'was already on. start-speaker.ps1 -Off switches it off'; throw '' }
  foreach ($k in 'g30spk', 'g30spkq') { $f = "$src\$k.sys"; if (-not (Test-Path $f)) { throw "$k.sys is missing. Run build-g30spk.ps1 and build-g30spk.ps1 -Quiet first" }; if ((Get-AuthenticodeSignature $f).Status -ne 'Valid') { throw "$k.sys is not trusted here, nothing done" }; $sha["$k.sys"] = (Get-FileHash $f).Hash }
  if (Test-Path $stage) {     # the driver was loaded when Windows ended. Normal, unless there is a crash dump from after that moment
    $s = Get-Item $stage; $d = @(Get-ChildItem $dumps -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -gt $s.LastWriteTime })
    $trial = "$(Get-Content $stage)" -match 'trial|listen'
    if ($d.Count -or $trial) {
      Say "!! Windows stopped during '$(Get-Content $stage)', driver loaded at $($s.LastWriteTime.ToString('s'))"; foreach ($f in $d) { Say "   dump: $($f.FullName), $($f.Length) bytes, $($f.LastWriteTime.ToString('s'))" }
      foreach ($n in 'g30spk', 'g30spkq') { $null = Stop-Drv $n }; Move-Item $stage $bad -Force
    } else { Remove-Item $stage -Force }
  }
  if (Test-Path $bad) { throw "Windows stopped before while this driver was loaded. It stays off. Delete $bad only after the cause is known" }
  $n = @(Get-Audio | Where-Object { $_.Status -eq 'OK' -and [int]$_.Problem -eq 0 }).Count
  if ($n -ne 4) { throw "only $n of 4 audio devices run. Run start-sound.ps1 first" }
  foreach ($n in 'g30spk', 'g30spkq') { if (Test-Path "$reg\$n") { $null = Stop-Drv $n } }
  $known = "$(Get-Content $pass -ErrorAction SilentlyContinue)".Trim() -eq $sha['g30spk.sys']
  if (-not $known -and $Auto) { throw 'this driver has not passed its silent trial here, the speaker stays off' }
  if (-not $known) {
    Write-Host "`
Silent trial, about 20 seconds. The speaker stays off.`
"; Say '-- silent trial'
    Set-Stage 'trial'; Start-Drv 'g30spkq'; $mid = $null
    try { $cpu = (Get-Process -Id 4).TotalProcessorTime.TotalMilliseconds; Start-Tone -40 3; Start-Sleep 3; Start-Tone -40 3; $cpu = (Get-Process -Id 4).TotalProcessorTime.TotalMilliseconds - $cpu; $mid = Get-Live 'g30spkq' } finally { $v = Stop-Drv 'g30spkq'; Remove-Item $stage -Force -ErrorAction SilentlyContinue }
    Show-Live $v; Say "   Windows itself used $([math]::Round($cpu)) ms of processor time meanwhile"
    $no = @(); if ($null -eq $v -or $null -eq $mid) { $no += 'no report' } else {
      if ($v[35] -ne 1) { $no += 'not the silent driver' }; if ($v[15] -ne 0x1852) { $no += 'chip ID' }; if ($v[3] -lt 2) { $no += "it noticed $($v[3]) of 2 sounds" }; if ($v[4]) { $no += 'faults' }; if ($v[20]) { $no += 'bus errors' }; if ($v[9]) { $no += 'the safety timer fired' }
      if ($v[21]) { $no += 'the reset pin did not stop the chip' }; if ($v[10] -band 0x100) { $no += 'the output was on' }; if ($v[16] -ne 0x4064) { $no += 'volume limit' }; if ($v[14] -lt 20) { $no += 'too few settings watched' }; if ($v[29]) { $no += 'lock' }; if ($v[13] -gt 100000) { $no += 'gaps too long' }; if ($v[1] -ne 6) { $no += 'did not end cleanly' } }
    if ($no.Count) { throw "silent trial not passed: $($no -join ', '). The speaker was not switched on" }
    Say '== SILENT TRIAL PASSED'
    Write-Host "`
Now the speaker. A quiet tone of 2 seconds. Phone at arm's length, not at your ear.`
"
    if ((Ask 'Type p and Enter to switch the speaker on and play it, q to stop' 'pq') -eq 'q') { throw 'stopped by you' }
  }
  Set-Stage $(if ($known) { 'on' } else { 'listen' }); Start-Drv 'g30spk'
  if (-not $known) {
    $a = 'n'
    foreach ($db in -16, -10, -4) {
      Say "-- tone $db dB, limit -24 dB, together $($db - 24) dB before the Windows volume"; Start-Tone $db 2; Start-Sleep -Milliseconds 300; $v = Get-Live 'g30spk'; Show-Live $v
      if ($null -eq $v -or $v[4]) { $null = Stop-Drv 'g30spk'; Remove-Item $stage -Force; throw 'the driver reported a fault, switched off again' }
      $a = Ask 'What did you hear? y = a clean tone, n = nothing, x = something else (noise, click, crackle)' 'ynx'; Say "   you heard: $(switch ($a) { 'y' { 'a clean tone' } 'x' { 'something else' } default { 'nothing' } })"; if ($a -ne 'n') { break }
      if ($db -ne -4 -and (Ask 'Type p and Enter for the next one, 6 dB louder, q to stop' 'pq') -eq 'q') { break }
    }
    if ($a -ne 'y') { Show-Live (Stop-Drv 'g30spk'); Remove-Item $stage -Force; throw 'no clean tone, switched off again' }
    if ($src -ne $work) { Copy-Item "$src\g30spk.sys", "$src\g30spkq.sys", $tone, "$PSScriptRoot\start-speaker.ps1" $work -Force }; [IO.File]::WriteAllText($pass, $sha['g30spk.sys']); Set-Stage 'on'
  }
  if (-not (Test-Running 'g30spk')) { throw 'the driver is not running' }
  $end = 'ON until the next restart. start-speaker.ps1 -Off switches it off, start-speaker.ps1 again shows its status'
} catch { if ($_.Exception.Message) { Say "!! $($_.Exception.Message)" } }
Say "== SPEAKER: $end"; Say '== end'
