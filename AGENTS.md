# Repository Guidelines

- WindNinja is a C++ terrain wind model. The mass-consistent solver and
  the OpenFOAM momentum solver are separate paths.
- For mass-solver work, trace the normal CLI path into the mass-consistent
  implementation in src/ninja. Verify the call chain on the current branch.
- Use the project's existing CMake configuration and test conventions.
  Document the exact configure, build, and test commands that worked.
- Preserve CLI and API behavior, numerical defaults, convergence and
  cancellation handling, and support for existing build configurations.
- Measure solver and end-to-end runtime with the same inputs and build
  settings. Compare wind fields and convergence before claiming a speedup.


## Project Structure

- `src/ninja/` contains the wind-modeling core and C API. The CLI lives in `src/cli/`, the Qt GUI in `src/gui/`, and OpenFOAM integration in `src/ninjafoam/`. Standalone utilities have their own directories under `src/`.
- `autotest/` contains C++ tests, CLI configuration cases, and C API examples. See `data/` for runtime assets and tutorial cases, `images/` for interface graphics, `doc/` for documentation sources, and `scripts/` for dependency and automation scripts.

## Build and Run

Use CMake 3.16 or newer and a C++20-capable compiler, as required by the root `CMakeLists.txt`. See `CONTRIBUTING.md` for platform setup and `scripts/build_deps_ubuntu_*.sh` for Ubuntu dependencies.

```sh
cmake -S . -B build -DNINJA_GUI=OFF -DBUILD_TESTING=ON
cmake --build build --parallel
WINDNINJA_DATA="$PWD/data" ./build/src/cli/WindNinja_cli --help
```

These commands configure a CLI build with tests, compile it, and display CLI options using the source tree's runtime data. Enable `NINJA_GUI` for the Qt interface.

## Coding Style and Naming

Match the surrounding code and naming conventions in the module you edit. Use descriptive names and follow the checked-in `.clang-format` settings for new C++ code, including two-space indentation, spaces instead of tabs, attached braces, and an 80-column limit. Keep formatting changes focused and build without introducing warnings.

## Testing

Run the configured Boost.Test and CTest suite with `WINDNINJA_DATA="$PWD/data" ctest --test-dir build --output-on-failure`. Use `-R <pattern>` to select tests. Name new C++ test files `test_<feature>.cpp` and register new cases in `autotest/CMakeLists.txt`. Enable `RUN_CFG_TESTS` for CLI cases under `autotest/config/pass/` and `autotest/config/fail/`. `RUN_SLOW_TESTS` adds slower cases such as DEM downloads. See `.github/workflows/testing.yml` for CI exclusions.

## Commits and Pull Requests

Keep commits focused and use a short, descriptive subject that names the change. Reference related issues, following examples such as `for #772` in history or `Fixes #123` in `CONTRIBUTING.md`. Open the PR from a feature branch, describe the change and its purpose, and report the tests you ran.
