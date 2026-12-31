find_package(Qt6 REQUIRED COMPONENTS Widgets Test WebEngineWidgets WebChannel)
if(NOT TARGET GDAL::GDAL)
    find_package(GDAL REQUIRED)
endif()
set(gui_dir "${PROJECT_SOURCE_DIR}/src/gui")
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC_SEARCH_PATHS "${gui_dir}")

add_executable(test_gui
    test_gui.cpp
    ${gui_dir}/mainWindow.ui
    ${gui_dir}/surfaceInput.cpp
    ${gui_dir}/mapBridge.cpp
    ${gui_dir}/appState.cpp
    ${gui_dir}/pointInitializationInput.cpp
    ${gui_dir}/weatherModelInput.cpp
    ${PROJECT_SOURCE_DIR}/wn-resources.qrc)
target_include_directories(test_gui PRIVATE "${gui_dir}")
target_link_libraries(test_gui PRIVATE Qt6::Test Qt6::WebEngineWidgets Qt6::WebChannel ninja GDAL::GDAL)

foreach(test IN ITEMS consoleDock comboPopupPlacement solveProgress solverMessages solveCompletion surfaceDownload preferenceShutdown mapPreferences domainSelection demFootprintMeasurements demPreview navigationIconScaling momentumBeforePointInitialization solverCompatibility
                      stationSelection stationTimes localStationFiles downloadedForecast previousRuns timestepMetadata timestepPicker)
    add_test(NAME gui_${test} COMMAND test_gui ${test})
    set_tests_properties(gui_${test} PROPERTIES LABELS "gui;map" TIMEOUT 60
        ENVIRONMENT "WINDNINJA_DATA=${PROJECT_SOURCE_DIR}/data;QT_QPA_PLATFORM=offscreen;LIBGL_ALWAYS_SOFTWARE=1;QTWEBENGINE_CHROMIUM_FLAGS=--disable-gpu")
endforeach()
set_property(TEST gui_timestepPicker gui_preferenceShutdown APPEND PROPERTY LABELS webengine)
