$ErrorActionPreference = 'Stop'
$bin = "$env:RUNNER_TEMP\WindNinja\bin"
$env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
$gui = Start-Process "$bin\WindNinja.exe" -WorkingDirectory $bin -PassThru
try {
  # Allow the splash screen to close before checking the main window.
  if ($gui.WaitForExit(10000)) { throw "GUI exited with $($gui.ExitCode)" }
  $gui.Refresh()
  if ($gui.MainWindowHandle -eq [IntPtr]::Zero -or !$gui.Responding) {
    throw 'No responsive WindNinja window'
  }
  $modules = $gui.Modules.FileName
  if ($modules -notcontains "$bin\libomp.dll" -or ($modules -match '\\(libomp140.*|vcomp140)\.dll$')) {
    throw 'GUI did not load the packaged LLVM OpenMP runtime exclusively'
  }
} finally {
  if (!$gui.HasExited) { $gui.Kill() }
}
