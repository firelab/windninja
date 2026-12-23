# AGENTS Instructions

WindNinja is a C++ scientific application developed at the USDA Forest Service
Fire Sciences Laboratory. It models terrain-influenced winds for wildland fire
research and operations, with support for weather-model initialization and
geospatial processing. Prioritize scientific correctness, reproducibility,
maintainability, and compatibility across supported platforms.

## Repository Structure

- `CMakeLists.txt` configures the project and its build options. `vcpkg.json`
  describes package dependencies, and `VERSION` provides the project version.
- `src/` contains the application and command-line utilities:
  - `src/ninja/` contains the modeling core, shared initialization and output
    code, and the C API.
  - `src/cli/` contains the CLI executable entry point.
  - `src/gui/` contains the Qt desktop application and its map interface.
  - `src/ninja/ninjafoam.cpp` is the OpenFOAM driver used by the modeling
    core. Trace its callers and the `NINJAFOAM`-guarded code in `src/ninja/`
    when changing solver selection or OpenFOAM initialization.
  - `src/ninjafoam/` contains WindNinja's OpenFOAM-specific source code,
    organized into versioned directories (`2.2.0/`, `9/`, and `11/`) for
    version-dependent boundary conditions, utilities, and build files.
  - `src/fetch_dem/` and `src/fetch_station/` contain elevation and weather
    station fetch utilities.
  - `src/flow_separation_grid/` and `src/slope_aspect_grid/` contain terrain
    processing utilities.
  - `src/solar_grid/` contains the solar grid utility.
  - `src/hrrr_to_kmz/` and `src/wrf_to_kmz/` convert weather model data to KMZ.
  - `src/output_converter/` and `src/stl_converter/` contain output conversion
    tools.
  - `src/surface_input_nodata_filler/` contains a utility for filling missing
    surface input values.
- `autotest/` contains the C++ test suite, test support code, CLI configuration
  cases in `autotest/config/`, and C API examples and data in `autotest/api/`.
- `data/` contains runtime assets and sample inputs, including tutorial cases
  in `data/tutorial/`, OpenFOAM case templates in `data/ninjafoam/` (also
  arranged by supported OpenFOAM version), and sample terrain and weather data.
- `doc/` contains documentation, including Doxygen material and user tutorials.
- `images/` contains documentation and application images, including GUI icons
  in `images/icons/`.
- `scripts/` contains build and automation scripts; `scripts/git/` contains Git
  hooks and related helpers.
- `README.md`, `CONTRIBUTING.md`, `NEWS.md`, `CITATION`, and the license and
  contributor files provide project usage, development, release, and attribution
  information.

## Build Insructions

- Use CMake 3.16 or newer and a C++20 compiler. See `CONTRIBUTING.md` and the
  CI workflows for platform setup, supported options, and test exclusions.
- Reuse a compatible out-of-source build when available. For a fresh CLI build:

  ```sh
  cmake -S . -B build -DNINJA_GUI=OFF -DBUILD_TESTING=ON
  cmake --build build --parallel
  WINDNINJA_DATA="$PWD/data" ./build/src/cli/WindNinja_cli --help
  WINDNINJA_DATA="$PWD/data" ctest --test-dir build --output-on-failure
  ```
- To build the Qt GUI, configure a separate build directory with `NINJA_GUI`
  enabled, then build and launch the GUI executable:

  ```sh
  cmake -S . -B build-gui -DNINJA_GUI=ON -DBUILD_TESTING=ON
  cmake --build build-gui --parallel
  WINDNINJA_DATA="$PWD/data" ./build-gui/src/gui/WindNinja
  ```
- GUI builds require the Qt dependencies supported by the current platform;
  see `CONTRIBUTING.md` and the CI workflows for setup details.

## Testing Standards

- Run the narrowest relevant CTest cases first, then the broader suite when the
  change warrants it. Report the commands run and any failures or exclusions.
- For C++ tests, follow the existing Boost.Test patterns and register new tests
  in `autotest/CMakeLists.txt` using the `test_<feature>.cpp` naming convention.
- For CLI changes, run the relevant configuration cases with `RUN_CFG_TESTS`
  enabled; use `RUN_SLOW_TESTS` only when the change requires those slower
  cases.
- For C API changes, check the affected examples or tests under `autotest/api/`
  as well as relevant C++ coverage.
- For solver or numerical changes, compare representative wind fields,
  iteration counts, and residuals, and state the expected equivalence or
  tolerance as described above.
- For parallel changes, validate both single-thread and multi-thread runs.
- Keep generated test outputs and reports under `files/`.

## Development Standards

- Preserve existing worktree changes and keep diffs focused.
- Preserve CLI and API behavior, scientific defaults, convergence and
  cancellation handling, and supported builds unless the task calls for a
  change.
- For geospatial changes, check units, coordinate reference systems, grid
  orientation, wind direction conventions, NoData, and height references as
  relevant.
- For numerical changes, state whether the goal is bitwise equivalence,
  agreement within a justified tolerance, or an intentional model change.
  Compare representative wind fields, iteration counts, and residuals when
  changing a solver.
- For performance work, establish a baseline and repeat measurements with
  matching inputs, optimized build settings, hardware, and thread placement.
  Report solver and end-to-end time, and measure peak memory when the change
  affects allocations. For parallel changes, check dependencies and shared
  writes, then validate with one and multiple threads.
- Follow `CONTRIBUTING.md` for commit and pull request conventions.

## Coding Standards

- Format new or changed C++ code with the checked-in `.clang-format` file.
- Preserve unrelated formatting and follow the surrounding conventions when
  editing existing code.
- Use clear names and keep changes focused on the requested feature or fix.
- Don't add comments to code unless they explain non-obvious behavior or
  scientific assumptions.

## Output Conventions

- Always store generated files (PR reviews, reports, scratch output) under `files/`.
- Create `files/` if it doesn't exist.

## Boundaries

- Don't perform large cross-package refactors without asking.
- Don't introduce new dependencies with broad impact without asking.
- Don't migrate changes or remove data without asking.
- Don't change code unrelated to the feature, bug, or task.
- Never commit secrets, credentials, or tokens.
- Never use destructive git operations unless explicitly requested.
- Always provide concise, succinct responses unless otherwise asked.

## References

- `README.md` for dependencies and project info
- `CONTRIBUTING.md` for contriubtion guidelines
- `.github/workflows/` for CI build and test configuration.
