# mc-record.ps1 (23 Dec) - on the phone: puts a recorder between Minecraft and OpenGL. F8 in the game saves one frame step by step. No admin rights needed, no driver change.
param([string]$Choice, [string]$Scope = 'User', [string]$Out, [string]$To = $PSScriptRoot)
$dir = Join-Path $env:LOCALAPPDATA 'mcrec'; $dll = Join-Path $dir 'mcrec.dll'; $ask = -not $Choice
if (-not $Out) { $Out = [Environment]::GetEnvironmentVariable('MCREC_OUT', $Scope) }
if (-not $Out) { $Out = if (Test-Path 'G:\') { 'G:\' } else { $env:LOCALAPPDATA } }
function Show-Now { $l = [Environment]::GetEnvironmentVariable('SDL_OPENGL_LIBRARY', $Scope); 'recorder: ' + $(if ($l) { "ON ($l), recordings go to $Out" } else { 'OFF' }) }
if ($ask) { Show-Now; ''; '1  Recorder on'; '2  Recorder off'; '3  Copy the newest recording to the share'; '4  Show the state'; '5  Record now without F8 (10 seconds to go back to the game)'; ''; $Choice = Read-Host 'Number' }
$log = @("== mc-record $(Get-Date -Format s), choice $Choice")
if ($Choice -in '1', '2' -and $ask -and (Get-Process java, javaw -ErrorAction SilentlyContinue)) { 'NOTE: Java is still running. The change only counts after the game AND the launcher are closed and opened again.' }
if ($Choice -eq '1') {
  try {
    New-Item -ItemType Directory -Force $dir | Out-Null; Copy-Item (Join-Path $PSScriptRoot 'mcrec.dll') $dll -Force -ErrorAction Stop
    [Environment]::SetEnvironmentVariable('MCREC_OUT', $Out, $Scope); [Environment]::SetEnvironmentVariable('SDL_OPENGL_LIBRARY', $dll, $Scope)
    $log += Show-Now; $q = Get-PSDrive ($Out.Substring(0, 1)) -ErrorAction SilentlyContinue; if ($q) { $log += 'free there: {0:N1} GB (the recorder needs 2 GB)' -f ($q.Free / 1GB) }
    $log += 'Now: close the game and the launcher, open the launcher again, enter the world, stand still, press F8. Square bottom left: blue = recorder loaded (first 5 minutes), red = recording, green = finished, yellow = under 2 GB free.'
  } catch { $log += "!! $($_.Exception.Message) (is the game still open?)" }
} elseif ($Choice -eq '2') {
  [Environment]::SetEnvironmentVariable('SDL_OPENGL_LIBRARY', $null, $Scope); $log += Show-Now; $log += 'Close and open the launcher again. Recordings are kept.'
} elseif ($Choice -eq '3') {
  $r = Get-ChildItem (Join-Path $Out 'mcrec') -Directory -Filter 'rec-*' -ErrorAction SilentlyContinue | Sort-Object LastWriteTime -Descending | Select-Object -First 1
  if (-not $r) { $log += "!! no recording in $(Join-Path $Out 'mcrec')" } else {
    $c = @(Get-Content (Join-Path $r.FullName 'calls.txt') -Tail 1 -ErrorAction SilentlyContinue); if ("$c" -notmatch 'finished') { $log += '!! this recording did not finish; copied anyway' }
    $tar = Join-Path $env:windir 'Sysnative\tar.exe'; if (-not (Test-Path $tar)) { $tar = Join-Path $env:windir 'System32\tar.exe' }
    $z = Join-Path $To ($r.Name + '.tar.gz'); 'Packing, this can take a few minutes...'; Push-Location $r.Parent.FullName; & $tar -czf $z $r.Name; $ok = $LASTEXITCODE; Pop-Location
    $log += if ($ok -eq 0) { 'copied {0} ({1:N0} MB)' -f $z, ((Get-Item $z).Length / 1MB) } else { "!! tar failed with code $ok" }
  }
} elseif ($Choice -eq '4') {
  $log += Show-Now; $log += 'running: ' + $(if ($j = @(Get-Process java, javaw, prismlauncher -ErrorAction SilentlyContinue)) { ($j | ForEach-Object { "$($_.Name) since $($_.StartTime.ToString('HH:mm:ss'))" }) -join ', ' } else { 'no launcher, no game' })
  $s = Join-Path $Out 'mcrec\status.txt'; if (Test-Path $s) { $log += 'last lines of the recorder:'; $log += @(Get-Content $s -Tail 12) } else { $log += 'the recorder was never loaded by a game' }
} elseif ($Choice -eq '5') {
  $d = Join-Path $Out 'mcrec'; if (-not (Test-Path (Join-Path $d 'status.txt'))) { $log += '!! the recorder was never loaded by a game: choice 1, then restart the launcher' } else { 'Go back to the game window now...'; if ($ask) { Start-Sleep 10 }; Set-Content (Join-Path $d 'go.txt') 'go'; Start-Sleep 3; if (Test-Path (Join-Path $d 'go.txt')) { Remove-Item (Join-Path $d 'go.txt'); $log += '!! no running game answered' } else { $log += 'the game took the request: wait for the green square' } }
} else { $log += 'nothing changed' }
$log; try { [IO.File]::AppendAllLines((Join-Path $To 'mc-record.txt'), [string[]]$log) } catch { "!! log not saved: $($_.Exception.Message)" }
if ($ask) { Read-Host 'Enter to close' }
