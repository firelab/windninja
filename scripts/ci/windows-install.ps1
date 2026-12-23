$ErrorActionPreference = 'Stop'
$installer = Get-Item WindNinja-*-win64.exe
$expected = (Get-Content "$($installer.FullName).sha256").Split(' ')[0]
if ((Get-FileHash $installer.FullName).Hash -ne $expected) { throw 'Checksum mismatch' }
$root = "$env:RUNNER_TEMP\WindNinja"
$setup = Start-Process $installer.FullName -ArgumentList "/S /D=$root" -Wait -PassThru
if ($setup.ExitCode) { throw "Installer exited with $($setup.ExitCode)" }
foreach ($file in 'bin\WindNinja.exe', 'bin\QtWebEngineProcess.exe',
         'bin\platforms\qwindows.dll', 'bin\resources\icudtl.dat',
         'bin\etc\controlDict', 'share\windninja\licenses\OpenFOAM\COPYING',
         'bin\platforms\linux64mingw-w64DPOpt\bin\simpleFoam.exe',
         'bin\platforms\linux64mingw-w64DPOpt\lib\libWindNinja.dll',
         'bin\libomp.dll', 'share\windninja\licenses\llvm-openmp\LICENSE.TXT', 'share\windninja\date_time_zonespec.csv',
         'share\windninja\proj-data\data\proj.db') {
  if (!(Test-Path "$root\$file")) { throw "Missing installed file: $file" }
}
$env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
& "$root\bin\WindNinja_cli.exe" --help
if ($LASTEXITCODE) { exit $LASTEXITCODE }
