# WindNinja repository guidelines

WindNinja is a C++ scientific application developed at the USDA Forest Service
Fire Sciences Laboratory. It models terrain-influenced winds for wildland fire
research and operations, with support for weather-model initialization and
geospatial processing. Prioritize scientific correctness, reproducibility,
maintainability, and compatibility across supported platforms.

## Project structure

- `src/ninja/` contains the modeling core, C API, and shared CLI logic.
  `src/cli/` contains the CLI entry point and `src/gui/` contains the Qt GUI.
- The mass-consistent solver and OpenFOAM momentum solver are separate paths.
  The OpenFOAM driver is in `src/ninja/ninjafoam.cpp`, with OpenFOAM code in
  `src/ninjafoam/`. For solver changes, trace the relevant entry point through
  the current implementation before editing.
- `autotest/` contains C++ tests, CLI configurations, and C API examples.
  `data/` contains runtime assets and tutorial cases, `doc/` contains
  documentation, and `scripts/` contains dependency and automation scripts.

## Build and test

Use CMake 3.16 or newer and a C++20 compiler. See `CONTRIBUTING.md` and the CI
workflows for platform setup, supported options, and test exclusions. Reuse a
compatible out-of-source build when available. For a fresh CLI build:

```sh
cmake -S . -B build -DNINJA_GUI=OFF -DBUILD_TESTING=ON
cmake --build build --parallel
WINDNINJA_DATA="$PWD/data" ./build/src/cli/WindNinja_cli --help
WINDNINJA_DATA="$PWD/data" ctest --test-dir build --output-on-failure
```

Use CTest's `-R <pattern>` to run relevant Boost.Test or CLI cases. Enable
`RUN_CFG_TESTS` for CLI configuration tests and `RUN_SLOW_TESTS` for slower
tests such as DEM downloads. Register new C++ tests in `autotest/CMakeLists.txt`
and follow existing `test_<feature>.cpp` naming. Report the commands used,
test results, and any validation gaps.

## Development and numerical validation

- Preserve existing worktree changes and keep diffs focused. Match surrounding
  conventions and use the checked-in `.clang-format` settings for new C++.
- Preserve CLI and API behavior, scientific defaults, convergence and
  cancellation handling, and supported builds unless the task calls for a
  change. For geospatial changes, check units, coordinate reference systems,
  grid orientation, wind direction conventions, NoData, and height references
  as relevant.
- For numerical changes, state whether the goal is bitwise equivalence,
  agreement within a justified tolerance, or an intentional model change.
  Compare wind fields, iteration counts, and residuals when changing a solver.
- For performance work, establish a baseline and repeat measurements with
  matching inputs, optimized build settings, hardware, and thread placement.
  Report both solver and end-to-end time and measure peak memory when the
  change affects allocations. For parallel changes, check dependencies and
  shared writes, then validate with one and multiple threads.
- Follow `CONTRIBUTING.md` for commit and pull request conventions.
