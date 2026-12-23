$ErrorActionPreference = 'Stop'
$root = "$env:RUNNER_TEMP\WindNinja"
$examples = "$root\etc\windninja\example-files"
$env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
$platform = "$root\bin\platforms\linux64mingw-w64DPOpt"
Write-Host "VC++ 2010 runtime present: $(Test-Path "$env:SystemRoot\System32\msvcr100.dll")"
# Exercise the native loader separately so a missing transitive DLL
# reports its Windows status code instead of a generic solver error.
$systemPath = $env:PATH
$env:PATH = "$platform\bin;$platform\lib;$systemPath"
$env:WM_PROJECT_DIR = "$root\bin"
& "$platform\bin\blockMesh.exe" -help
if ($LASTEXITCODE) { throw "blockMesh startup failed: $LASTEXITCODE" }
$env:PATH = $systemPath
Remove-Item Env:WM_PROJECT_DIR
foreach ($threads in 1, 2) {
  $out = New-Item -ItemType Directory "$env:RUNNER_TEMP\foam-$threads"
  $cfg = "$out\run.cfg"
  # Short installation smoke test, not a convergence benchmark.
  Get-Content "$examples\cli_momentumSolver_diurnal.cfg" |
    ForEach-Object {
      $_ -replace '^num_threads .*', "num_threads = $threads" `
         -replace '^elevation_file .*', "elevation_file = $examples\missoula_valley.tif" `
         -replace '^number_of_iterations .*', 'number_of_iterations = 50' `
         -replace '^write_goog_output .*', 'write_goog_output = false' `
         -replace '^write_ascii_output .*', 'write_ascii_output = true'
    } | Set-Content $cfg
  Add-Content $cfg "output_path = $out"
  $started = Get-Date
  & "$root\bin\WindNinja_cli.exe" $cfg | Tee-Object -FilePath "$out\run.log"
  if ($LASTEXITCODE) {
    $status = '0x{0:X8}' -f $LASTEXITCODE
    Get-WinEvent -FilterHashtable @{LogName='Application'; Id=1000; StartTime=$started} -ErrorAction SilentlyContinue |
      Where-Object { $_.Message -match 'WindNinja_cli' } |
      Select-Object -ExpandProperty Message
    Get-ChildItem $examples -Recurse -Filter 'log.*' | ForEach-Object {
      Write-Host $_.FullName
      Get-Content $_ -Tail 25
    }
    throw "OpenFOAM failed with $threads process(es), CLI exit code $status"
  }
  if (!(Select-String -Quiet -Path "$out\run.log" -Pattern 'Sampling at requested output height')) {
    throw 'OpenFOAM did not reach output sampling'
  }
  foreach ($field in 'vel', 'ang') {
    $grid = Get-Item "$out\*_$field.asc"
    if (!$grid -or !$grid.Length) { throw "Missing OpenFOAM $field grid" }
  }
}
