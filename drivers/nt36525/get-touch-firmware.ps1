param([Parameter(Mandatory)][string]$Super, [string]$Out, [string]$SevenZip = "$env:ProgramFiles\7-Zip\7z.exe")
$ErrorActionPreference = 'Stop'; if (-not $Out) { $Out = "$PSScriptRoot\firmware" }; $name = 'djn1_nt36525c_novatek_ts_fw.bin'
if (-not (Test-Path $SevenZip)) { throw '7-Zip not found. Install it, or give its path with -SevenZip.' }
if (-not (Test-Path -LiteralPath $Super -PathType Leaf)) { throw "$Super is missing" }
$Super = (Resolve-Path -LiteralPath $Super).Path; $null = New-Item -ItemType Directory -Force $Out; $Out = (Resolve-Path $Out).Path; $tmp = "$Out\tmp"
if (Test-Path $tmp) { Remove-Item $tmp -Recurse -Force }
try {
  foreach ($slot in 'vendor_a', 'vendor_b') {
    $null = & $SevenZip x -y "-o$tmp" $Super "$slot.img"; $v = Get-Item "$tmp\$slot.img" -ErrorAction SilentlyContinue
    if (-not $v -or -not $v.Length) { continue }
    $null = & $SevenZip e -y "-o$tmp" $v.FullName "firmware\$name"; $f = Get-Item "$tmp\$name" -ErrorAction SilentlyContinue
    if ($f -and $f.Length -ge 0x100 -and $f.Length -le 0x22000) { Copy-Item $f.FullName $Out -Force; "Done: $Out\$name, $($f.Length) bytes, from $slot"; return }
  }
  throw "$name was not found in $Super. 7-Zip 23 or newer is needed to open this image."
} finally { if (Test-Path $tmp) { Remove-Item $tmp -Recurse -Force } }
