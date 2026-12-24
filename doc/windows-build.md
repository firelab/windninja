# Windows installer builds

The [Windows build](../.github/workflows/windows-build.yml) runs on pull
requests, pushes to master, and manual dispatch. It builds with
`FIRELAB_PACKAGE=OFF` and no embedded keys. Download `windows-installer`
for the NSIS installer and SHA-256 checksum. Set `CUSTOM_SRTM_API_KEY` at
runtime to download SRTM data with this build.

The [Firelab Windows installer](../.github/workflows/windows-firelab.yml)
runs on version tags such as `4.0.0` or `v4.0.0`, or manually on master or
an approved tag. It produces `windows-firelab-installer`. Both workflows
[build and test](../.github/workflows/windows-common.yml) the x64 Release
GUI and CLI and verify the installation on a separate Windows runner.

## Configure official releases

Before running the official build, create the GitHub Actions environment
`firelab-release`. Require reviewer approval and restrict deployments to
master and protected version tags. Review the selected commit before
approval. Move any repository-level installer secrets into this environment.

- `NINJA_GUI_SRTM_API_KEY` and `NINJA_CLI_SRTM_API_KEY` supply SRTM downloads.
- `LF_PRIORITY_CODE` enables priority LANDFIRE requests.
- `GS_ACCESS_KEY_ID` and `GS_SECRET_ACCESS_KEY` authenticate Google Cloud Storage requests.

**Anyone who downloads the artifact can recover all five values.** Only
approve credentials authorized for public distribution. Keep private cloud
credentials out of this workflow. Environment approval controls the build,
not access to the resulting artifact.

The official build requires all five single-line values and verifies them
in both executables before packaging. For a local build, set
`FIRELAB_PACKAGE=ON` and point `FIRELAB_KEY_DIR` to a private directory with
one file per setting named exactly as above. Keep the build directory private.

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

Local builds can set `LF_PRIORITY_CODE_FILE` to a file containing the
single-line code without enabling `FIRELAB_PACKAGE`. Reconfigure after
changing the file. The legacy CMake variable `LF_PRIORITY_CODE` is used only
when `FIRELAB_PACKAGE` is enabled and no file is supplied. At runtime, `LF_PRIORITY_CODE` overrides the default.
