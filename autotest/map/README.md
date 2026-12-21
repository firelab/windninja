# Offline map regression tests

Run these commands from the repository root with the native build dependencies
and Node.js 18 or newer installed. The JavaScript tests use the viewer's bundled
libraries and Node's built-in test runner. They require no npm install, Qt
display, network services, or API tokens.

```sh
cmake -S . -B build -DNINJA_GUI=OFF -DBUILD_TESTING=ON -DSKIP_GETDATE=ON -DDISABLE_THREDDS_UPDATE=ON
cmake --build build --target test_main --parallel 2
WINDNINJA_DATA="$PWD/data" ctest --test-dir build -L map --output-on-failure
```

Use a separate build directory if you already have a GUI build. Without Node,
CMake registers only the native writer tests under the map label. Reconfigure
after installing Node to enable the JavaScript tests.

Run a single script with `node --test autotest/map/test_playback.js`.
For the archive reader, use `ctest --test-dir build -R '^test_fgbz_reader$' --output-on-failure`.
CTest runs the C++ writer first, passes the archive path through
`WINDNINJA_TEST_FGBZ`, and deletes the archive after the reader finishes.

The tests exercise data and interactions with simulated map and Qt callbacks.
They do not start Qt WebEngine or verify WebGL rendering.

## Qt integration tests

With Qt 6 Test, Widgets, WebEngineWidgets and WebChannel installed, use a
GUI-enabled build for the combined suite.

```sh
cmake -S . -B build-gui -DNINJA_GUI=ON -DBUILD_TESTING=ON -DSKIP_GETDATE=ON -DDISABLE_THREDDS_UPDATE=ON
cmake --build build-gui --target test_main test_gui --parallel 2
WINDNINJA_DATA="$PWD/data" ctest --test-dir build-gui -L map --output-on-failure
```

Use `-L gui` to run just the Qt tests. Each case runs in a fresh process with
the offscreen Qt platform. The tests exercise the map bridge, point setup,
forecast selection and DEM rendering using local data. The forecast test
starts at the file selection step after a successful download.

The `webengine` test uses the packaged page, timestep picker and WebChannel
with simulated map callbacks. It needs a host that permits Chromium to launch
its subprocesses. Use `-L gui -LE webengine` to run the remaining Qt cases
on restricted hosts. These checks do not exercise live downloads or WebGL.
