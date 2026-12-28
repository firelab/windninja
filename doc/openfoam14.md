# Experimental OpenFOAM 14 support on Ubuntu

From the WindNinja repository root on Ubuntu 26.04, with Universe enabled, run the dependency installer as your regular user.

```bash
./scripts/build_deps_ubuntu_2604.sh
source /opt/openfoam14/etc/bashrc
cmake -S . -B build -DNINJA_GUI=ON -DNINJAFOAM=ON -DBUILD_TESTING=ON
cmake --build build --parallel
```

The installer uses the Foundation amd64 repository, builds `libWindNinja.so` and `applyInit` in your OpenFOAM 14 user directories, and selects 14 for future Bash sessions. Sourcing the setup file activates it in the current shell. Launch WindNinja from that shell. A desktop launcher may have a different environment.

Set `NINJA_GUI=OFF` before the installer to skip Qt or `NINJAFOAM=OFF` to skip OpenFOAM. Use the matching CMake commands printed by the installer. Set `INSTALL_OPENFOAM=OFF` to reuse an existing installation under `/opt/openfoam14`. Set `SETUP_OPENFOAM_ENV=OFF` to leave your Bash configuration untouched.

Ubuntu 22.04 and 24.04 installers default to OpenFOAM 11. To try an existing OpenFOAM 14 installation on either release, run the following after installing WindNinja dependencies.

```bash
./scripts/build_openfoam.sh 14
source /opt/openfoam14/etc/bashrc
```

Use a new case directory when switching versions. To check an installed build with one and two processes, use a fresh work directory and pass the version explicitly.

```bash
cmake --install build --prefix "$PWD/files/install"
bash scripts/ci/verify-linux.sh "$PWD/files/install" "$PWD/files/check14" 14
```

## Turbulent viscosity and numerical agreement

The Foundation v14 RNG k-epsilon model bounds dissipation using `nutMaxCoeff`, the maximum ratio of turbulent to molecular kinematic viscosity. Its default of 100,000 clips mixing found in the v11 atmospheric simulations. The largest observed final internal ratio was about 489 million on the flat DEM. WindNinja uses one billion, the next power of ten above that observation. This retains a finite bound. Stronger winds or larger domains may reach it.

On Ubuntu 22.04, serial v14 replays with this bound reproduced the saved U, p, k, epsilon and nut files byte for byte from the initial 1e15 setting. The eight coarse cases used grass, 20 ft input and output heights and no diurnal adjustment. They covered flat_test, bell, bell_steep, big_butte, mackay and denali at 10 mph from 270°, plus Big Butte at 20 mph from 45° and Mackay at 5 mph from 135°. Only bell_steep met the 1e-5 residual criterion within 300 iterations. Agreement between cap settings does not establish equivalence between releases.

### Longer runs on the two largest local discrepancies

Each release reused its own initialized mesh. The v14 runs varied only the cap. The table gives the mean and maximum magnitude of the horizontal velocity vector difference from v11 in mph at matching raw surface coordinates after 900 iterations. These differ from scalar speed differences on the output grid.

| Terrain | Default 1e5 mean | Selected 1e9 mean | Selected 1e9 maximum | Largest residual v11 / v14 with 1e9 |
|---|---:|---:|---:|---:|
| Bell | 2.683 | 0.0063 | 1.48 | 0.00872 / 0.00824 |
| Big Butte | 1.641 | 0.0088 | 2.10 | 0.01348 / 0.01187 |

Neither release converged on these cases. At the location of the largest difference after 900 iterations, v14 alone changed by 0.94 mph on Bell and 1.54 mph on Big Butte between iterations 600 and 900. Reusing v11's mesh and initial fields in v14 also reproduced the original 300-iteration peaks to within 0.001 mph. This points to sensitivity during the flow solution. It does not establish a single cause or a bound on error for other terrain. Keep v14 experimental pending a mesh resolution study and validation against independent observations.

To reproduce the cap comparison, use the CLI with the settings above and 300 iterations. For each version copy the initialized case directories (0, 50, 51, constant and system for these coarse meshes) to a clean case directory. In system/controlDict set endTime to 951, writeInterval to 300 and purgeWrite to 0. Use separate copies for each v14 constant/momentumTransport setting. In each case directory, with its matching OpenFOAM environment active, run

```bash
foamRun -solver incompressibleFluid
foamPostProcess -func surfaces -time '52:'
```

Compare U_x and U_y at matching coordinates in postProcessing/surfaces at times 351, 651 and 951. Divide the vector difference magnitude in m/s by 0.44704 for mph. Check the final recorded residuals in postProcessing/residuals, including pressure, all three velocity components and both turbulence fields.
