param([Parameter(Mandatory)][string]$Original, [string]$Firmware, [string]$Out, [string]$Thumbprint)
$ErrorActionPreference = 'Stop'; if (-not $Firmware) { $Firmware = "$PSScriptRoot\firmware" }; if (-not $Out) { $Out = "$PSScriptRoot\out" }
Add-Type -Path "$PSScriptRoot\Delta.cs"
$kit = "${env:ProgramFiles(x86)}\Windows Kits\10\bin"; $tools = @{}
foreach ($t in 'signtool', 'makecat') {
  $f = Get-ChildItem "$kit\10.*\x64\$t.exe" -ErrorAction SilentlyContinue | Sort-Object { [version]$_.Directory.Parent.Name } | Select-Object -Last 1
  if (-not $f) { throw "$t.exe not found. Install the Windows SDK or WDK first." }; $tools[$t] = $f.FullName
}
$name = 'CN=moto g30 unofficial drivers (test)'
$cert = $(if ($Thumbprint) { Get-Item "Cert:\CurrentUser\My\$Thumbprint" } else { Get-ChildItem Cert:\CurrentUser\My | Where-Object { $_.Subject -eq $name -and $_.HasPrivateKey -and $_.NotAfter -gt (Get-Date).AddMonths(1) } | Select-Object -First 1 })
if (-not $cert) { $cert = New-SelfSignedCertificate -Type CodeSigningCert -Subject $name -CertStoreLocation Cert:\CurrentUser\My -NotAfter (Get-Date).AddYears(10) }
function Invoke-Tool([string]$tool, [string[]]$a) { $o = & $tools[$tool] $a 2>&1; if ($LASTEXITCODE) { throw "$tool failed: $($o -join ' ')" } }
function Read-Checked([string]$dir, $e) {
  $f = Join-Path $dir $(if ($e.from) { $e.from } else { $e.name }); if (-not (Test-Path -LiteralPath $f)) { throw "$f is missing" }
  $d = [IO.File]::ReadAllBytes($f); if ([Delta]::Hash($d) -ne $e.sha256) { throw "$f is another version. These patches only fit one version, nothing was built." }; , $d
}
function Save-Catalog([string]$new, [string]$dst, $list, [string]$cat) {
  $cdf = "[CatalogHeader]`r`nName=$cat.cat`r`nResultDir=$dst`r`nPublicVersion=0x0000001`r`nCatalogVersion=2`r`nHashAlgorithms=SHA256`r`nCATATTR1=0x10010001:OSAttr:2:10.0`r`n`r`n[CatalogFiles]`r`n"
  foreach ($n in $list) { $cdf += "<hash>$n=$dst\$n`r`n" }
  $tmp = Join-Path $env:TEMP "$new.cdf"; [IO.File]::WriteAllText($tmp, $cdf); Invoke-Tool makecat @($tmp); Remove-Item $tmp
  Invoke-Tool signtool @('sign', '/q', '/s', 'My', '/sha1', $cert.Thumbprint, '/fd', 'sha256', "$dst\$cat.cat")
}
function Build-Port($p) {
  $dst = Join-Path $Out $p.name; $list = New-Object Collections.Generic.List[string]
  if (Test-Path $dst) { Get-ChildItem $dst -File | Remove-Item -Force } else { $null = New-Item -ItemType Directory $dst }
  foreach ($n in $p.firmware) { if (-not (Test-Path -LiteralPath "$Firmware\$n")) { Remove-Item $dst -Recurse -Force; Write-Warning "$($p.name) skipped: $n is missing. Run get-firmware.ps1 with the dumps of your own phone."; return } }
  foreach ($e in $p.files) {
    $d = Read-Checked $Original $e; if ($e.steps) { $d = [Delta]::Apply($d, [string[]]$e.steps); if ([Delta]::Hash($d) -ne $e.result) { throw "$($e.as): wrong result" } }
    [IO.File]::WriteAllBytes("$dst\$($e.as)", $d); if ($e.steps -and $e.as -like '*.sys') { Invoke-Tool signtool @('sign', '/q', '/s', 'My', '/sha1', $cert.Thumbprint, '/fd', 'sha256', "$dst\$($e.as)") }
    $list.Add($e.as)
  }
  foreach ($n in $p.firmware) { Copy-Item -LiteralPath "$Firmware\$n" "$dst\$n" -Force; $list.Add($n) }
  if ($p.inf) {
    $base = [Delta]::Join([string[]]@($p.inf.from | ForEach-Object { [Delta]::Lines((Read-Checked $Original $_)) })); $i = [Delta]::Apply($base, [string[]]$p.inf.steps)
    if ([Delta]::Hash($i) -ne $p.inf.result) { throw "$($p.name).inf: wrong result" }
  } else { $i = [Delta]::Join([Delta]::Lines([IO.File]::ReadAllBytes("$PSScriptRoot\inf\$($p.name).inf"))) }
  [IO.File]::WriteAllBytes("$dst\$($p.name).inf", $i); $list.Add("$($p.name).inf"); Save-Catalog $p.name $dst $list $p.name
  "$($p.name): $($list.Count) files, $(@($p.files | Where-Object { $_.steps }).Count) patched, signed"
}
$null = New-Item -ItemType Directory -Force $Out; $Out = (Resolve-Path $Out).Path
$null = Export-Certificate -Cert $cert -FilePath "$Out\g30-test.cer"
foreach ($pf in Get-ChildItem "$PSScriptRoot\patches\*.json") {
  $p = Get-Content $pf.FullName -Raw | ConvertFrom-Json
  if ($p.name) { Build-Port $p; continue }
  $src = Join-Path $Original $p.source; $new = $p.source -replace '7180', '6115'; $dst = Join-Path $Out $new
  if (Test-Path $dst) { Get-ChildItem $dst -File | Remove-Item -Force } else { $null = New-Item -ItemType Directory $dst }
  $list = New-Object Collections.Generic.List[string]
  foreach ($e in $p.files) {
    $d = Read-Checked $src $e; $base = [IO.Path]::GetFileNameWithoutExtension($e.name); $n = $(if ($p.rename -contains $base) { ($base -replace '7180$', '6115') + [IO.Path]::GetExtension($e.name) } else { $e.name })
    if ($e.steps) { $d = [Delta]::Apply($d, [string[]]$e.steps); if ([Delta]::Hash($d) -ne $e.result) { throw "$($e.name): wrong result" } }
    [IO.File]::WriteAllBytes("$dst\$n", $d); if ($e.steps) { Invoke-Tool signtool @('sign', '/q', '/s', 'My', '/sha1', $cert.Thumbprint, '/fd', 'sha256', "$dst\$n") }
    $list.Add($n)
  }
  $l = [Delta]::ApplyLines([Delta]::Lines((Read-Checked $src $p.inf)), [string[]]$p.inf.steps)
  if ([Delta]::Hash([Delta]::Join($l)) -ne $p.inf.result) { throw "$($p.inf.name): wrong result" }
  $re = '(?i)(?<![\w])(' + ($p.rename -replace '7180$' -join '|') + ')7180(?![\w])'
  $l = @($l | ForEach-Object { ($_ -replace $re, '${1}6115') -replace '^(\s*(?:QC|QUALCOMM)\s*=\s*)"[^"]*"', '$1"moto g30 port (unofficial)"' })
  [IO.File]::WriteAllBytes("$dst\$new.inf", [Delta]::Join($l)); $list.Add("$new.inf")
  Save-Catalog $new $dst $list $new
  "$new`: $($list.Count) files, $(@($p.files | Where-Object { $_.steps }).Count) patched, signed"
}
"Done: $Out"
