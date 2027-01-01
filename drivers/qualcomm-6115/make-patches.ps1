param([Parameter(Mandatory)][string]$Original, [Parameter(Mandatory)][string]$Patched, [string[]]$Package = @('qcsmmu7180', 'qciommu7180', 'QcTrEE7180', 'qcdx7180'))
$ErrorActionPreference = 'Stop'
Add-Type -Path "$PSScriptRoot\Delta.cs"
$null = New-Item -ItemType Directory -Force "$PSScriptRoot\patches"
foreach ($p in $Package) {
  $o = (Resolve-Path "$Original\$p").Path; $n = (Resolve-Path "$Patched\$p").Path
  $files = New-Object Collections.ArrayList; $rename = New-Object Collections.ArrayList; $inf = $null; $literal = 0
  foreach ($f in Get-ChildItem $o -File | Sort-Object Name) {
    if ($f.Extension -eq '.cat') { continue }
    $a = [IO.File]::ReadAllBytes($f.FullName); $b = [IO.File]::ReadAllBytes("$n\$($f.Name)"); $e = [ordered]@{ name = $f.Name; sha256 = [Delta]::Hash($a) }
    if ($f.Extension -eq '.inf') {
      $la = [Delta]::Lines($a); $lb = [Delta]::Lines($b); $ops = [Delta]::MakeLines($la, $lb)
      if (($([Delta]::ApplyLines($la, $ops)) -join "`n") -cne ($lb -join "`n")) { throw "$($f.Name): patch does not reproduce the file" }
      $e.result = [Delta]::Hash([Delta]::Join($lb)); $e.steps = $ops; $inf = $e; continue
    }
    if ($e.sha256 -ne [Delta]::Hash($b)) {
      $u = [Delta]::Unsign($b); $ops = [Delta]::Make($a, $u)
      if ([Delta]::Hash([Delta]::Apply($a, $ops)) -ne [Delta]::Hash($u)) { throw "$($f.Name): patch does not reproduce the file" }
      $e.result = [Delta]::Hash($u); $e.steps = $ops; $null = $rename.Add($f.BaseName)
      $ops | Where-Object { $_[0] -eq 'D' } | ForEach-Object { $literal += ($_.Length - 2) / 2 }
    } elseif ($p -eq 'qcdx7180' -and $f.BaseName -match '^qcdx\w*(um|compiler)7180$') { $null = $rename.Add($f.BaseName) }
    $null = $files.Add($e)
  }
  $null = $rename.Add($p)
  [IO.File]::WriteAllText("$PSScriptRoot\patches\$($p -replace '7180').json", (([ordered]@{ source = $p; rename = @($rename | Sort-Object); inf = $inf; files = @($files) } | ConvertTo-Json -Depth 5) -replace "`r", '') + "`n")
  '{0}: {1} files, {2} patched, {3} bytes of our own code and data' -f $p, $files.Count, @($files | Where-Object { $_.steps }).Count, $literal
}
