param([Parameter(Mandatory)][string]$Original, [Parameter(Mandatory)][string]$Patched, [string[]]$Package)
$ErrorActionPreference = 'Stop'
Add-Type -Path "$PSScriptRoot\Delta.cs"
$list = Get-Content "$PSScriptRoot\packages.json" -Raw | ConvertFrom-Json
foreach ($p in $list) {
  if ($Package -and $Package -notcontains $p.name) { continue }
  $dir = "$Patched\$($(if ($p.was) { $p.was } else { $p.name }))"; $files = New-Object Collections.ArrayList; $literal = 0
  foreach ($f in $p.files.PSObject.Properties) {
    $a = [IO.File]::ReadAllBytes("$Original\$($f.Value)"); $b = [IO.File]::ReadAllBytes("$dir\$($f.Name)")
    $e = [ordered]@{ from = $f.Value; as = $f.Name -replace '^(qcwlan)7180', '${1}6115'; sha256 = [Delta]::Hash($a) }
    if (@($p.unchanged) -notcontains $f.Name) {
      $u = $(if ($f.Name -match '\.sys$') { [Delta]::Unsign($b) } else { $b }); $n = $(if ($f.Name -match '\.sys$') { [Delta]::Unsign($a) } else { $a })
      if ([Delta]::Hash($u) -ne [Delta]::Hash($n)) {
        $ops = [Delta]::Make($a, $u); if ([Delta]::Hash([Delta]::Apply($a, $ops)) -ne [Delta]::Hash($u)) { throw "$($f.Name): patch does not reproduce the file" }
        $e.result = [Delta]::Hash($u); $e.steps = $ops; $ops | Where-Object { $_[0] -eq 'D' } | ForEach-Object { $literal += ($_.Length - 2) / 2 }
      }
    }
    $null = $files.Add($e)
  }
  $i = @(Get-ChildItem "$dir\*.inf"); if ($i.Count -ne 1) { throw "$dir has $($i.Count) INF files" }
  $l = [Delta]::Lines([IO.File]::ReadAllBytes($i[0].FullName)) | Where-Object { $_.Trim() -and $_ -notmatch '^\s*;' } | ForEach-Object {
    $t = $_ -replace '"Caprip local test"', '"moto g30 port (unofficial)"' -replace '"Caprip driver disk"', '"moto g30 driver disk"' -replace '(?i)^(\s*(?:COMP|QUALCOMM|QCOM)\s*=\s*)"[^"]*"', '$1"moto g30 port (unofficial)"' -replace 'qcwlan7180\.sys', 'qcwlan6115.sys'
    if ($p.name -eq 'qcgpio6115') { $t = $t -replace '^CatalogFile\s*=.*$', 'CatalogFile=qcgpio6115.cat' }; $t.TrimEnd()
  }
  $new = [Delta]::Join([string[]]$l); $o = [ordered]@{ name = $p.name; files = @($files) }
  if ($p.inf) {
    $base = [Delta]::Join([string[]]@($p.inf | ForEach-Object { [Delta]::Lines([IO.File]::ReadAllBytes("$Original\$_")) }))
    $ops = [Delta]::MakeText($base, $new); if ([Delta]::Hash([Delta]::Apply($base, $ops)) -ne [Delta]::Hash($new)) { throw "$($p.name): INF patch does not reproduce the file" }
    $o.inf = [ordered]@{ from = @($p.inf | ForEach-Object { [ordered]@{ name = $_; sha256 = [Delta]::Hash([IO.File]::ReadAllBytes("$Original\$_")) } }); result = [Delta]::Hash($new); steps = $ops }
  } else { [IO.File]::WriteAllBytes("$PSScriptRoot\inf\$($p.name).inf", $new) }
  if ($p.firmware) { $o.firmware = $p.firmware }
  [IO.File]::WriteAllText("$PSScriptRoot\patches\$($p.name).json", (($o | ConvertTo-Json -Depth 6) -replace "`r", '') + "`n")
  '{0}: {1} files, {2} patched, {3} bytes of our own code and data' -f $p.name, $files.Count, @($files | Where-Object { $_.steps }).Count, $literal
}
