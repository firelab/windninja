# Windows installer builds

The [Windows build workflow](../.github/workflows/windows-build.yml) runs on
pushes to `master` and `windows-build-automation`, version tags such as `4.0.0`
or `v4.0.0`, and pull requests targeting `master` or `gui-maplibre`. You can
also start it manually. It builds and tests the x64 Release GUI and CLI
with the mass and OpenFOAM momentum solvers, packages them with NSIS, and verifies the installation on
a separate runner. Download the `windows-installer` artifact from a successful
run for the installer and its SHA-256 checksum.

## Checking dependency reuse

The first build on a branch may need to compile all dependencies. Later runs
can reuse two independent caches.

- **Qt** uses the automatic cache in `install-qt-action`. Check the **Install
  Qt for MSVC** log for the cache key and restore status.
- **vcpkg** stores compiled packages in the runner's temporary
  `vcpkg-archives` directory. The cache key includes the MSVC toolset version
  and a hash of `vcpkg.json`, which includes the pinned baseline. After a
  manifest change, the workflow can restore an earlier cache for the same
  toolset. vcpkg checks package compatibility before reuse.

A GitHub cache hit only confirms that an archive was downloaded. Search the
**Build the x64 Release GUI and CLI** log for `Restored` to see how many
packages vcpkg actually reused. Cache misses trigger ordinary dependency
builds. WindNinja executables and installers are always built from source.

To force a cold build, delete the corresponding branch caches under
**Actions → Caches** before starting a new run.

## OpenFOAM on Windows

The workflow verifies the SHA-256 of the [Firelab OpenFOAM 2.2.x archive](https://github.com/firelab/OpenFOAM-2.2.x)
at the pinned revision before extracting it. Update the revision and checksum
together when changing the distribution. For local builds, set
`NINJAFOAM=ON` and point `FOAM_MINGW_PATH` at the extracted directory
containing `etc` and `platforms`. The installer uses these paths relative to
WindNinja.exe. No system-wide OpenFOAM installation is needed.

The bundled MPI library also requires the x64 Visual C++ 2010 SP1 runtime,
even for serial runs. CI passes the signed [Microsoft redistributable](https://www.microsoft.com/en-us/download/details.aspx?id=26999)
as `OPENFOAM_VC10_REDIST`. NSIS installs it if the native runtime is absent.
Local packagers who omit that option must provide this prerequisite separately.

## LANDFIRE priority

Pull requests build with standard priority. Other Windows workflow runs use the GitHub Actions secret `LF_PRIORITY_CODE` as
the default for LANDFIRE requests from the GUI and CLI. The workflow checks
that both binaries contain the configured value. If the secret is absent or
blank, the build warns and produces a standard-priority installer.

Only use a code approved for distribution to installer recipients. The
default is recoverable from the binaries. It can also appear in HTTP
traces. Keep build directories and network traces private.

Local builds can set `LF_PRIORITY_CODE_FILE` to a file containing the
single-line code without enabling `FIRELAB_PACKAGE`. Reconfigure after
changing the file. The legacy CMake variable `LF_PRIORITY_CODE` is used only
when `FIRELAB_PACKAGE` is enabled and no file is supplied. At runtime, `LF_PRIORITY_CODE` overrides the default.
