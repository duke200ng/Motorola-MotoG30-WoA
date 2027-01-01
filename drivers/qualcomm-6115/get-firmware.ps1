param([Parameter(Mandatory)][string]$Dumps, [string]$Out, [string]$SevenZip = "$env:ProgramFiles\7-Zip\7z.exe")
$ErrorActionPreference = 'Stop'; if (-not $Out) { $Out = "$PSScriptRoot\firmware" }
if (-not (Test-Path $SevenZip)) { throw '7-Zip not found. Install it, or give its path with -SevenZip.' }
$sizes = [ordered]@{ 'modem_a.img' = 0; 'fsg_a.img' = 67108864; 'persist.img' = 0; 'modemst1.img' = 2621440; 'modemst2.img' = 2621440; 'fsc.img' = 131072 }
foreach ($n in $sizes.Keys) {
  $f = Get-Item -LiteralPath "$Dumps\$n" -ErrorAction SilentlyContinue; if (-not $f) { throw "$n is missing in $Dumps. Nothing was written." }
  if ($sizes[$n] -and $f.Length -ne $sizes[$n]) { throw "$n has $($f.Length) bytes, expected $($sizes[$n]). Dump it again. Nothing was written." }
}
foreach ($n in 'modemst1.img', 'modemst2.img') {
  $b = [IO.File]::ReadAllBytes("$Dumps\$n"); $same = $true; for ($i = 1; $i -lt 4096; $i++) { if ($b[$i] -ne $b[0]) { $same = $false; break } }
  if ($same) { throw "$n is empty. The modem would lose its identity with it. Nothing was written." }
}
$null = New-Item -ItemType Directory -Force $Out; $Out = (Resolve-Path $Out).Path; $tmp = Join-Path $Out 'tmp'
if (Test-Path $tmp) { Remove-Item $tmp -Recurse -Force }
function Expand-Image([string]$name, [string[]]$what) {
  $null = & $SevenZip x -y "-o$tmp\$name" "$Dumps\$name.img" $what; if ($LASTEXITCODE -gt 1) { throw "7-Zip could not read $name.img, exit $LASTEXITCODE" }; "$tmp\$name"
}
function Expand-Linked([string]$name) {
  $files = New-Object Collections.Generic.List[string]; $links = @{}; $path = $null; $dir = $false; $link = ''
  foreach ($l in @(& $SevenZip l -slt -sccUTF-8 "$Dumps\$name.img") + 'Path = ') {
    if ($l -match '^Path = (.*)$') { if ($path -and -not $dir) { if ($link) { $links[$path] = $link } else { $files.Add($path) } }; $path = $Matches[1]; $dir = $false; $link = ''; if ($path -like "*$name.img") { $path = $null } }
    elseif ($l -match '^Folder = \+') { $dir = $true } elseif ($l -match '^Symbolic Link = (.+)$') { $link = $Matches[1] }
  }
  $list = "$tmp\$name.txt"; [IO.File]::WriteAllLines($list, $files); $null = & $SevenZip x -y -scsUTF-8 "-o$tmp\$name" "$Dumps\$name.img" "@$list"; if ($LASTEXITCODE) { throw "7-Zip could not read $name.img, exit $LASTEXITCODE" }
  $root = [IO.Path]::GetFullPath("$tmp\$name")
  foreach ($k in $links.Keys) {
    $t = $k; for ($i = 0; $i -lt 8 -and $links.ContainsKey($t); $i++) { $t = [IO.Path]::GetFullPath((Join-Path (Split-Path (Join-Path $root $t)) $links[$t])); if (-not $t.StartsWith("$root\")) { throw "$k points outside $name.img" }; $t = $t.Substring($root.Length + 1) }
    $null = New-Item -ItemType Directory -Force (Split-Path "$root\$k"); Copy-Item -LiteralPath "$root\$t" "$root\$k"
  }
  $root
}
function Join-Parts([string]$dir, [string]$name, [string]$to, [uint32]$max) {
  $m = [IO.File]::ReadAllBytes("$dir\$name.mdt"); if ([BitConverter]::ToUInt32($m, 0) -ne 0x464C457F -or $m[4] -ne 1) { throw "$name.mdt is not a 32-bit firmware header" }
  $po = [BitConverter]::ToInt32($m, 28); $pn = [BitConverter]::ToUInt16($m, 44); $seg = New-Object Collections.ArrayList; $len = 0; $lo = [uint32]::MaxValue; $hi = 0
  for ($i = 0; $i -lt $pn; $i++) {
    $o = $po + 32 * $i; $s = [pscustomobject]@{ n = $i; type = [BitConverter]::ToUInt32($m, $o); off = [BitConverter]::ToInt32($m, $o + 4); pa = [BitConverter]::ToUInt32($m, $o + 12); size = [BitConverter]::ToInt32($m, $o + 16); mem = [BitConverter]::ToUInt32($m, $o + 20); kind = ([BitConverter]::ToUInt32($m, $o + 24) -shr 24) -band 7 }
    $null = $seg.Add($s); if ($s.size) { $len = [math]::Max($len, $s.off + $s.size) }; if ($s.type -eq 1 -and $s.kind -ne 2 -and $s.mem) { $lo = [math]::Min($lo, $s.pa); $hi = [math]::Max($hi, [uint64]$s.pa + $s.mem) }
  }
  if ($hi - $lo -gt $max) { throw "$name needs more memory than the firmware table reserves" }
  $r = New-Object byte[] $len; $hash = $null
  foreach ($s in $seg) {
    if (-not $s.size) { continue }
    $f = '{0}\{1}.b{2:00}' -f $dir, $name, $s.n; if (-not (Test-Path $f)) { throw "$([IO.Path]::GetFileName($f)) is missing" }
    $d = [IO.File]::ReadAllBytes($f); if ($d.Length -ne $s.size) { throw "$([IO.Path]::GetFileName($f)) has the wrong size" }; [Array]::Copy($d, 0, $r, $s.off, $d.Length); if ($s.kind -eq 2) { $hash = [BitConverter]::ToString($d) }
  }
  if (-not $hash) { throw "$name has no signature part" }
  $sha = [Security.Cryptography.SHA256]::Create(), [Security.Cryptography.SHA384]::Create(); $n = 0
  foreach ($s in $seg) { if ($s.size -and $s.kind -ne 2) { $ok = $false; foreach ($h in $sha) { if ($hash.Contains([BitConverter]::ToString($h.ComputeHash($r, $s.off, $s.size)))) { $ok = $true } }; if (-not $ok) { throw "$name part $($s.n) does not match its signature" }; $n++ } }
  [IO.File]::WriteAllBytes("$Out\$to", $r); "${to}: $n parts match the signature"
}
try {
  $m = (Expand-Image 'modem_a' @('image\modem.*', 'image\adsp.*', 'image\bdwlan_caprip_ipa.bin', 'image\wlanmdsp.mbn', 'image\*.jsn')) + '\image'
  Join-Parts $m 'modem' 'g30_modem.mbn' 0x06900000
  Join-Parts $m 'adsp' 'g30_adsp.mbn' 0x01C00000
  foreach ($c in @(('bdwlan_caprip_ipa.bin', 'bdwlan.bin'), ('bdwlan_caprip_ipa.bin', 'bdwlanu.bin'), ('wlanmdsp.mbn', 'wlanmdsp.mbn'), ('modemr.jsn', 'modemr.jsn'), ('modemuw.jsn', 'modemuw.jsn'), ('adspr.jsn', 'adspr.jsn'), ('adspua.jsn', 'adspua.jsn'))) { Copy-Item "$m\$($c[0])" "$Out\$($c[1])" -Force }
  foreach ($c in @(('modemst1', 'bootmodem_fs1'), ('modemst2', 'bootmodem_fs2'), ('fsg_a', 'bootmodem_fsg'), ('fsc', 'bootmodem_fsc'))) { Copy-Item "$Dumps\$($c[0]).img" "$Out\$($c[1])" -Force; (Get-Item "$Out\$($c[1])").IsReadOnly = $false }
  $rfs = "$Out\rfs"; if (Test-Path $rfs) { Remove-Item $rfs -Recurse -Force }; $null = New-Item -ItemType Directory "$rfs\readonly\vendor"
  $p = Expand-Image 'persist' @('rfs\msm\mpss', 'rfs\shared'); $f = Expand-Linked 'fsg_a'
  Copy-Item "$p\rfs\msm\mpss" "$rfs\readwrite" -Recurse; Copy-Item "$p\rfs\shared" "$rfs\shared" -Recurse; Copy-Item $f "$rfs\readonly\vendor\fsg" -Recurse
  Get-ChildItem $rfs -Recurse -Directory -Force | Where-Object { $_.Name -in 'lost+found', '[SYS]' } | Remove-Item -Recurse -Force
  $n = @(Get-ChildItem $rfs -Recurse -File -Force).Count; if (-not (Test-Path "$rfs\readwrite\dhob.bin")) { throw 'persist has no modem factory data (dhob.bin). The modem would refuse to go online.' }
  "rfs: $n files"
} finally { if (Test-Path $tmp) { Remove-Item $tmp -Recurse -Force } }
"Done: $Out"
'These files belong to this one phone and hold its IMEI. Keep them private and never put them on another phone.'
