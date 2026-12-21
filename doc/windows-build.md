# Windows installer builds

The [Windows build workflow](../.github/workflows/windows-build.yml) runs on
pushes to `windows-build-automation`. It builds the x64 Release GUI and CLI
without OpenFOAM, packages them with NSIS, and verifies the installation on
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
