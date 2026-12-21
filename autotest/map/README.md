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
