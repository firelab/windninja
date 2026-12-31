$ErrorActionPreference = 'Stop'
$bin = "$env:RUNNER_TEMP\WindNinja\bin"
$env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
$gui = Start-Process "$bin\WindNinja.exe" -WorkingDirectory $bin -PassThru
try {
  # Allow the splash screen to close before checking the main window.
  $deadline = [DateTime]::UtcNow.AddSeconds(30)
  do {
    if ($gui.WaitForExit(500)) { throw "GUI exited with $($gui.ExitCode)" }
    $gui.Refresh()
    $ready = $gui.MainWindowHandle -ne [IntPtr]::Zero -and $gui.Responding
  } while (!$ready -and [DateTime]::UtcNow -lt $deadline)

  if (!$ready) {
    throw "No responsive WindNinja window after 30 seconds (MainWindowHandle=$($gui.MainWindowHandle), Responding=$($gui.Responding), HasExited=$($gui.HasExited))"
  }
  $modules = $gui.Modules.FileName
  if ($modules -notcontains "$bin\libomp.dll" -or ($modules -match '\\(libomp140.*|vcomp140)\.dll$')) {
    throw 'GUI did not load the packaged LLVM OpenMP runtime exclusively'
  }
} finally {
  if (!$gui.HasExited) { $gui.Kill() }
}
