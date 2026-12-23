$ErrorActionPreference = 'Stop'
$root = "$env:RUNNER_TEMP\WindNinja"
$examples = "$root\etc\windninja\example-files"
$env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
foreach ($threads in 1, 2) {
  $out = New-Item -ItemType Directory "$env:RUNNER_TEMP\wind-$threads"
  $cfg = "$out\run.cfg"
  Get-Content "$examples\cli_domainAverage.cfg" |
    Where-Object { $_ -notmatch '^write_(goog|shapefile|farsite)' } |
    ForEach-Object {
      $_ -replace '^num_threads .*', "num_threads = $threads" -replace '^elevation_file .*', "elevation_file = $examples\missoula_valley.tif"
    } | Set-Content $cfg
  Add-Content $cfg "output_path = $out"
  & "$root\bin\WindNinja_cli.exe" $cfg
  if ($LASTEXITCODE) { exit $LASTEXITCODE }
}
foreach ($field in 'vel', 'ang') {
  $one = Get-FileHash "$env:RUNNER_TEMP\wind-1\*_$field.asc"
  $two = Get-FileHash "$env:RUNNER_TEMP\wind-2\*_$field.asc"
  if (!$one -or $one.Hash -ne $two.Hash) { throw "Different or missing $field grids" }
}
