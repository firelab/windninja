# THIS SOFTWARE WAS DEVELOPED AT THE ROCKY MOUNTAIN RESEARCH STATION (RMRS)
# MISSOULA FIRE SCIENCES LABORATORY BY EMPLOYEES OF THE FEDERAL GOVERNMENT
# IN THE COURSE OF THEIR OFFICIAL DUTIES. PURSUANT TO TITLE 17 SECTION 105
# OF THE UNITED STATES CODE, THIS SOFTWARE IS NOT SUBJECT TO COPYRIGHT
# PROTECTION AND IS IN THE PUBLIC DOMAIN. RMRS MISSOULA FIRE SCIENCES
# LABORATORY ASSUMES NO RESPONSIBILITY WHATSOEVER FOR ITS USE BY OTHER
# PARTIES,  AND MAKES NO GUARANTEES, EXPRESSED OR IMPLIED, ABOUT ITS QUALITY,
# RELIABILITY, OR ANY OTHER CHARACTERISTIC.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
# OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL
# THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
# FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
# DEALINGS IN THE SOFTWARE.

#cmake_minimum_required(VERSION 3.16)

include_directories(${PROJECT_SOURCE_DIR}/src/ninja
                    ${NETCDF_INCLUDES}
                    ${GDAL_SYSTEM_INCLUDE} ${GDAL_INCLUDE_DIR}
                    ${CURL_INCLUDE_DIRS}
                    ${Boost_INCLUDE_DIRS})

set(TEST_SOURCES test_main.cpp
                 test_station_inputs.cpp
                 test_contain.cpp
                 test_srtm.cpp
                 test_gdal_fetch.cpp
                 test_gdal_output.cpp
                 test_fgbz_output.cpp
                 test_gdal_util.cpp
                 test_grid_interp.cpp
                 test_array2d.cpp
                 test_timezone.cpp
                 test_init.cpp
                 test_huvw_copy.cpp
                 #test_input_points.cpp
                 test_buffer_grid.cpp
                 test_ninjaunits.cpp
                 test_stl.cpp
                 test_rmtree.cpp
                 test_utm.cpp)
if(WINDNINJA_EXPERIMENTAL_STENCIL)
    set(TEST_SOURCES ${TEST_SOURCES} test_stencil_candidate.cpp)
endif()
if(WITH_LCP_CLIENT)
    set(TEST_SOURCES ${TEST_SOURCES} test_landfireclient.cpp)
endif(WITH_LCP_CLIENT)

if(ENABLE_GMTED)
    set(TEST_SOURCES ${TEST_SOURCES} test_gmted.cpp)
endif(ENABLE_GMTED)

if(WITH_NOMADS_SUPPORT)
    set(TEST_SOURCES ${TEST_SOURCES}
                     test_simplenomadsclient.cpp
                     test_utctime.cpp)
endif(WITH_NOMADS_SUPPORT)

if(NINJAFOAM)
    #SET(TEST_SOURCES ${TEST_SOURCES}
    #                 test_foam.cpp)
endif(NINJAFOAM)

add_executable(test_main ${TEST_SOURCES})

target_link_libraries(test_main PRIVATE ninja Boost::unit_test_framework)

set(TEST_API FALSE)
if(TEST_API)
    add_executable( test_api test_capi.c )
    target_link_libraries(test_api ninja)
endif(TEST_API)

enable_testing()

add_test(NAME test_station_inputs COMMAND test_main --run_test=station_inputs)
set_tests_properties(test_station_inputs PROPERTIES LABELS map ENVIRONMENT "WINDNINJA_DATA=${PROJECT_SOURCE_DIR}/data")

add_test(NAME test_fgbz_output COMMAND test_main --run_test=fgbz)
set_tests_properties(test_fgbz_output PROPERTIES LABELS map)

# These exercise the scripts bundled in the viewer, without Qt or npm packages.
find_program(NODE_EXECUTABLE NAMES node nodejs)
if(NODE_EXECUTABLE)
    execute_process(COMMAND "${NODE_EXECUTABLE}" -p "process.versions.node.split('.')[0]"
                    OUTPUT_VARIABLE NODE_MAJOR OUTPUT_STRIP_TRAILING_WHITESPACE)
endif()
if(NODE_MAJOR GREATER_EQUAL 18)
    foreach(script test_wind_field map/test_legend map/test_playback map/test_stations map/test_fire map/test_domain)
        get_filename_component(name "${script}" NAME)
        add_test(NAME ${name} COMMAND "${NODE_EXECUTABLE}" --test "${CMAKE_CURRENT_SOURCE_DIR}/${script}.js")
        set_tests_properties(${name} PROPERTIES LABELS map)
    endforeach()

    set(archive "${CMAKE_CURRENT_BINARY_DIR}/map-test.fgbz")
    add_test(NAME test_fgbz_reader COMMAND "${NODE_EXECUTABLE}" --test "${CMAKE_CURRENT_SOURCE_DIR}/map/test_archive.js")
    add_test(NAME cleanup_fgbz COMMAND "${CMAKE_COMMAND}" -E remove -f "${archive}")
    set_tests_properties(test_fgbz_output test_fgbz_reader PROPERTIES ENVIRONMENT "WINDNINJA_TEST_FGBZ=${archive}")
    set_tests_properties(test_fgbz_output PROPERTIES FIXTURES_SETUP map_archive)
    set_tests_properties(test_fgbz_reader PROPERTIES FIXTURES_REQUIRED map_archive LABELS map)
    set_tests_properties(cleanup_fgbz PROPERTIES FIXTURES_CLEANUP map_archive LABELS map)
else()
    message(STATUS "Node.js 18+ unavailable; skipping JavaScript map tests")
endif()

if(NOT WIN32)
    add_test(NAME test_srtm_credential_logging COMMAND test_main --run_test=srtm/credential_logging)
    add_test(NAME test_https_verification COMMAND test_main --run_test=srtm/https_verification)
    set_tests_properties(test_https_verification PROPERTIES
        ENVIRONMENT "WINDNINJA_DATA=${PROJECT_SOURCE_DIR}/data;GDAL_HTTP_UNSAFESSL=NO")
endif()

if(TEST_API)
    add_test(test_capi test_api)
endif(TEST_API)

# contain Test Suite
add_test(NAME test_contain_point COMMAND test_main --run_test=contain/points)
add_test(NAME test_contain_polygon COMMAND test_main --run_test=contain/polygon)
add_test(NAME test_contain_polygon2 COMMAND test_main --run_test=contain/polygon2)

# grid_interp Test Suite
add_test(NAME test_grid_interp_order COMMAND test_main --run_test=grid_interp/order)

# array2d Test Suite
add_test(NAME test_array2d_constructor COMMAND test_main --run_test=array2d/constructor)

# timezone Test Suite
add_test(NAME test_timezone_boise COMMAND test_main --run_test=timezones/boise)
add_test(NAME test_timezone_denver_archive_hours COMMAND test_main --run_test=timezones/denver_archive_hours)
set_tests_properties(test_timezone_denver_archive_hours PROPERTIES ENVIRONMENT "WINDNINJA_DATA=${PROJECT_SOURCE_DIR}/data")

# init Test Suite
add_test(NAME test_init_gdal COMMAND test_main --run_test=init/gdal)
add_test(NAME test_huvw_copy COMMAND test_main --run_test=huvw_copy)

# buffer_grid Test Suite
add_test(NAME test_buffer_grid_init COMMAND test_main --run_test=buffer_grid/init_and_set)

# ninjaUnits Test Suite
add_test(NAME test_ninja_units COMMAND test_main --run_test=base_units/length_to_base_units)

# gdal_util
add_test(NAME test_gdal_util_center COMMAND test_main --run_test=gdal_util/center)

# landfireclient Test Suite - still experimental
if(WITH_LCP_CLIENT)
    add_test(NAME test_lcp_priority_query COMMAND test_main --run_test=landfireclient/priority_query)
    add_test(NAME test_landfireclient_extract COMMAND test_main --run_test=landfireclient/unzip)
endif(WITH_LCP_CLIENT)

# input_points Test Suite
if(NOT NINJA_GUI)
    # This test doesn't work
    #add_test(test_input_points_mackay
    #         test_main --run_test=input_points/mackay )
endif(NOT NINJA_GUI)

if(NINJA_GDAL_OUTPUT)
add_test(NAME test_gdal_output_shapefile COMMAND test_main --run_test=gdal_output/shapefile)

add_test(NAME test_gdal_output_write_arrow COMMAND test_main --run_test=gdal_output/write_arrow)

add_test(NAME test_gdal_output_arrow_west COMMAND test_main --run_test=gdal_output/arrow_west)

add_test(NAME test_gdal_output_kml COMMAND test_main --run_test=gdal_output/kml)

add_test(NAME test_gdal_output_kmz COMMAND test_main --run_test=gdal_output/kmz)

add_test(NAME test_gdal_output_kmz_color COMMAND test_main --run_test=gdal_output/kmz_color)
endif(NINJA_GDAL_OUTPUT)

if(NOT WIN32)
    add_test(NAME test_utm_boise COMMAND test_main --run_test=utm/boise)

    add_test(NAME test_utm_adelaide COMMAND test_main --run_test=utm/adelaide)
endif()

# ******************************************************************************
# Slow test section
# ******************************************************************************
if(RUN_SLOW_TESTS)
    get_property(before_slow DIRECTORY PROPERTY TESTS)
    # strm Test Suite
    # FIXME: Disable due to compilation issues.
    if(NOT WIN32)
        add_test(NAME test_srtm_us_box COMMAND test_main --run_test=srtm/us_box)
        add_test(NAME test_srtm_world_pt COMMAND test_main --run_test=srtm/world_point)
        #add_test(test_srtm_gdal
        #         test_main --run_test=srtm/gdal )

        #gmted Test Suite
        if(ENABLE_GMTED)
            add_test(NAME test_gmted_us COMMAND test_main --run_test=gmted/us)
            add_test(NAME test_gmted_world COMMAND test_main --run_test=gmted/world)
        endif(ENABLE_GMTED)
        add_test(NAME test_gdal_fetch_us_box COMMAND test_main --run_test=gdal_fetch/us_box)
    endif(NOT WIN32)

    if(WITH_LCP_CLIENT)
        add_test(NAME test_landfireclient_download_conus COMMAND test_main --run_test=landfireclient/mackay)
        add_test(NAME test_landfireclient_download_alaska COMMAND test_main --run_test=landfireclient/alaska)
        add_test(NAME test_landfireclient_download_alaska_bad_geom COMMAND test_main --run_test=landfireclient/alaska_bad_geom)
        add_test(NAME test_landfireclient_download_alaska_out COMMAND test_main --run_test=landfireclient/alaska_out)
        add_test(NAME test_landfireclient_download_hawaii COMMAND test_main --run_test=landfireclient/hawaii)
    endif(WITH_LCP_CLIENT)
    get_property(slow_tests DIRECTORY PROPERTY TESTS)
    list(REMOVE_ITEM slow_tests ${before_slow})
    foreach(test IN LISTS slow_tests)
        set_property(TEST ${test} APPEND PROPERTY LABELS network slow)
    endforeach()
endif(RUN_SLOW_TESTS)
    get_property(before_slow DIRECTORY PROPERTY TESTS)
if(WITH_NOMADS_SUPPORT)
    add_test(NAME nomads_nam_conus_3_hour_zip COMMAND test_main --run_test=simplenomadsclient/download_1 -- mackay nam_conus 3 4 0 zip)
    add_test(NAME nomads_nam_conus_0_hour_zip COMMAND test_main --run_test=simplenomadsclient/download_1 -- mackay nam_conus 0 1 0 zip)
    add_test(NAME nomads_rap_mackay_18_limit_zip COMMAND test_main --run_test=simplenomadsclient/download_1 -- mackay rap_conus 18 19 0 zip)
    add_test(NAME nomads_rap_north_america_1_zip COMMAND test_main --run_test=simplenomadsclient/download_1 -- mackay rap_north_america 1 2 0 zip)
    add_test(NAME nomads_nam_north_america_1_hour_zip COMMAND test_main --run_test=simplenomadsclient/download_1 -- mackay nam_north_america 1 1 0 zip)
    add_test(NAME nomads_rap_1_hour_zip COMMAND test_main --run_test=simplenomadsclient/download_1 -- mackay rap_conus 1 2 0 zip)
    add_test(NAME nomads_gfs_mackay_zip COMMAND test_main --run_test=simplenomadsclient/download_1 -- mackay gfs_global 1 1 0 zip)
    add_test(NAME nomads_gfs_alaska_zip COMMAND test_main --run_test=simplenomadsclient/download_1 -- alaska gfs_global 1 1 0 zip)
    add_test(NAME nomads_gfs_africa_zip COMMAND test_main --run_test=simplenomadsclient/download_1 -- africa gfs_global 1 1 0 zip)
    add_test(NAME nomads_gfs_south_america_zip COMMAND test_main --run_test=simplenomadsclient/download_1 -- south_america gfs_global 1 1 0 zip)
    add_test(NAME nomads_gfs_mackay_large_zip COMMAND test_main --run_test=simplenomadsclient/download_1 -- mackay_large gfs_global 12 5 0 zip)
    add_test(NAME nomads_nam_alaska_1_hour_zip COMMAND test_main --run_test=simplenomadsclient/download_1 -- alaska nam_alaska 1 2 0 zip)
    add_test(NAME nomads_hires_arw_conus_1_hour_zip COMMAND test_main --run_test=simplenomadsclient/download_1 -- mackay hires_arw_conus 1 2 0 zip)
    add_test(NAME nomads_hires_fv3_conus_1_hour_zip COMMAND test_main --run_test=simplenomadsclient/download_1 -- mackay hires_fv3_conus 1 2 0 zip)
    add_test(NAME nomads_hires_arw_ak_1_hour_zip COMMAND test_main --run_test=simplenomadsclient/download_1 -- mackay hires_arw_alaska 1 2 0 zip)
    add_test(NAME nomads_hires_fv3_ak_1_hour_zip COMMAND test_main --run_test=simplenomadsclient/download_1 -- mackay hires_fv3_alaska 1 2 0 zip)
    add_test(NAME nomads_hrrr_1_hour_zip COMMAND test_main --run_test=simplenomadsclient/download_1 -- mackay hrrr_conus 1 2 0 zip)
    add_test(NAME nomads_hrrr_ak_1_hour_zip COMMAND test_main --run_test=simplenomadsclient/download_1 -- alaska hrrr_alaska 1 2 0 zip)
    add_test(NAME nomads_hrrr_15_hour_zip COMMAND test_main --run_test=simplenomadsclient/download_1 -- mackay hrrr_conus 15 16 0 zip)
    add_test(NAME nomads_hrrr_ext_1_hour_zip COMMAND test_main --run_test=simplenomadsclient/download_1 -- mackay hrrr_conus_ext 1 2 0 zip)
    add_test(NAME nomads_buffer_1 COMMAND test_main --run_test=simplenomadsclient/download_1 -- small gfs_global 1 2 0 zip)
    if(NOMADS_EXPER_FORECASTS)
        add_test(NAME nomads_nam_nest_conus_1_hour_zip COMMAND test_main --run_test=simplenomadsclient/download_1 -- mackay nam_nest_conus 1 2 0 zip)
        add_test(NAME nomads_nest_conus_1_hour_zip COMMAND test_main --run_test=simplenomadsclient/download_1 -- mackay nam_nest_conus 1 2 0 zip)
        add_test(NAME nomads_nest_alaska_1_hour_zip COMMAND test_main --run_test=simplenomadsclient/download_1 -- mackay nam_nest_alaska 1 2 0 zip)
        add_test(NAME nomads_nam_narre_1_hour_zip COMMAND test_main --run_test=simplenomadsclient/download_1 -- mackay narre 1 2 0 zip)
    endif(NOMADS_EXPER_FORECASTS)
    if(NOMADS_RTMA)
        add_test(NAME nomads_rtma_conus_1_hour_zip COMMAND test_main --run_test=simplenomadsclient/download_1 -- mackay rtma_conus 1 1 0 zip)
    endif(NOMADS_RTMA)
    get_property(registered_tests DIRECTORY PROPERTY TESTS)
    foreach(test IN LISTS registered_tests)
        if(test MATCHES "^nomads_")
            set_property(TEST ${test} APPEND PROPERTY LABELS network)
            if(test MATCHES "rtma")
                set_property(TEST ${test} APPEND PROPERTY LABELS excluded_service)
            endif()
        endif()
    endforeach()

    # UTC
    add_test(NAME utc_create_1 COMMAND test_main --run_test=utc/create_1)
    add_test(NAME utc_add_hours_1 COMMAND test_main --run_test=utc/add_hours_1)
    add_test(NAME utc_add_hours_2 COMMAND test_main --run_test=utc/add_hours_2)
    add_test(NAME utc_add_hours_3 COMMAND test_main --run_test=utc/add_hours_3)
    add_test(NAME utc_add_hours_4 COMMAND test_main --run_test=utc/add_hours_4)
    add_test(NAME utc_add_hours_5 COMMAND test_main --run_test=utc/add_hours_5)
    add_test(NAME utc_add_hours_6 COMMAND test_main --run_test=utc/add_hours_6)
    add_test(NAME utc_add_hours_7 COMMAND test_main --run_test=utc/add_hours_7)
    add_test(NAME utc_add_hours_8 COMMAND test_main --run_test=utc/add_hours_8)
    add_test(NAME utc_add_hours_9 COMMAND test_main --run_test=utc/add_hours_9)
    add_test(NAME utc_now_1 COMMAND test_main --run_test=utc/now_1)
    add_test(NAME utc_compare_1 COMMAND test_main --run_test=utc/compare_1)
    add_test(NAME utc_compare_2 COMMAND test_main --run_test=utc/compare_2)
    add_test(NAME utc_compare_3 COMMAND test_main --run_test=utc/compare_3)
    add_test(NAME utc_timet_1 COMMAND test_main --run_test=utc/from_timet_1)
    add_test(NAME utc_iso_1 COMMAND test_main --run_test=utc/from_iso_1)
    add_test(NAME utc_iso_invalid_1 COMMAND test_main --run_test=utc/from_iso_invalid_1)
    add_test(NAME utc_strftime_1 COMMAND test_main --run_test=utc/strftime_1)
    add_test(NAME utc_copy_1 COMMAND test_main --run_test=utc/copy_1)
    add_test(NAME utc_copy_2 COMMAND test_main --run_test=utc/copy_2)
    add_test(NAME form_name_1 COMMAND test_main --run_test=simplenomadsclient/form_name_1)

    set_tests_properties(
        nomads_nam_conus_3_hour_zip
        nomads_nam_conus_0_hour_zip
        nomads_nam_north_america_1_hour_zip
        nomads_nam_alaska_1_hour_zip
        nomads_hires_arw_conus_1_hour_zip
        nomads_hires_fv3_conus_1_hour_zip
        nomads_hires_arw_ak_1_hour_zip
        nomads_hires_fv3_ak_1_hour_zip
        PROPERTIES DISABLED TRUE
    )
endif(WITH_NOMADS_SUPPORT)

if(NINJAFOAM)
    #add_test(sample_cloud_1
    #         test_main --run_test=ninjafoam/sample_cloud_1)
    add_test(NAME stl_1 COMMAND test_main --run_test=stl/stl_1)
    add_test(NAME stl_2 COMMAND test_main --run_test=stl/stl_2)
endif(NINJAFOAM)

add_test(NAME rmtree_1 COMMAND test_main --run_test=rmtree/rmtree_1)
if(NOT WIN32)
    add_test(NAME rmtree_sym_1 COMMAND test_main --run_test=rmtree/rmtree_sym_1)
    add_test(NAME rmtree_sym_2 COMMAND test_main --run_test=rmtree/rmtree_sym_2)
    add_test(NAME rmtree_sym_3 COMMAND test_main --run_test=rmtree/rmtree_sym_3)
endif()

if(WINDNINJA_EXPERIMENTAL_STENCIL)
    add_test(NAME test_stencil_candidate
             COMMAND test_main --run_test=stencil_candidate/*)
    if(OPENMP_SUPPORT AND OpenMP_CXX_FOUND)
        set_tests_properties(test_stencil_candidate PROPERTIES
                             ENVIRONMENT "OMP_NUM_THREADS=1;OMP_DYNAMIC=FALSE")
        add_test(NAME test_stencil_candidate_parallel
                 COMMAND test_main --run_test=stencil_candidate/*)
        set_tests_properties(test_stencil_candidate_parallel PROPERTIES
                             ENVIRONMENT "OMP_NUM_THREADS=4;OMP_DYNAMIC=FALSE"
                             PROCESSORS 4)
    endif()
endif()
if(TARGET WindNinja_cli)
    add_test(NAME test_mass_solver_selection
             COMMAND ${CMAKE_COMMAND}
                     "-DCLI=$<TARGET_FILE:WindNinja_cli>"
                     "-DDATA=${PROJECT_SOURCE_DIR}/data"
                     "-DSTENCIL=${WINDNINJA_EXPERIMENTAL_STENCIL}"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test_mass_solver_selection.cmake")
endif()
if(RUN_CFG_TESTS)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    message(STATUS "Generating cli tests...")
    file(GLOB cfgtests ${PROJECT_SOURCE_DIR}/autotest/config/pass/*.cfg)
    message(STATUS "GLOB: ${cfgtests}")
    file(MAKE_DIRECTORY ${PROJECT_BINARY_DIR}/autotest/config)
    file(MAKE_DIRECTORY ${PROJECT_BINARY_DIR}/autotest/config/pass)
    # Preserve historical CI exclusions while keeping these cases runnable locally.
    set(excluded_services ucar_ndfd ucar_gfs ucar_nam ucar_nam_ak wx1_config
        nomads_rtma nomads_arw_ak nomads_arw_conus nomads_nam_ak nomads_nam_conus
        nomads_fv3_ak nomads_fv3_conus nomads_nam_na)
    foreach(cfgtest ${cfgtests})
        get_filename_component(base ${cfgtest} NAME_WE)
        file(MAKE_DIRECTORY ${PROJECT_BINARY_DIR}/autotest/config/pass/${base})
        file(COPY ${cfgtest} DESTINATION ${PROJECT_BINARY_DIR}/autotest/config/pass/${base})
        message(STATUS "COMMAND ${PROJECT_BINARY_DIR}/autotest/pc ${PROJECT_BINARY_DIR}/autotest/config/pass/${base}/${base}.cfg elevation_file")
        execute_process(WORKING_DIRECTORY . COMMAND "${Python3_EXECUTABLE}" ${PROJECT_SOURCE_DIR}/autotest/config/pef.py ${PROJECT_BINARY_DIR}/autotest/config/pass/${base}/${base}.cfg elevation_file
                                OUTPUT_VARIABLE ELEV_FILE
                                OUTPUT_STRIP_TRAILING_WHITESPACE)
        string(STRIP ${ELEV_FILE} ELEV_FILE)
        file(COPY ${PROJECT_SOURCE_DIR}/data/${ELEV_FILE} DESTINATION
             ${PROJECT_BINARY_DIR}/autotest/config/pass/${base})
        message(STATUS "Copying elevation file: ${ELEV_FILE}")
        if(base STREQUAL "pastcast_hrrr")
            add_test(NAME cfg_pastcast_hrrr COMMAND "${CMAKE_COMMAND}"
                     "-DCLI=$<TARGET_FILE:WindNinja_cli>" "-DCFG=${cfgtest}"
                     "-DDATA=${PROJECT_SOURCE_DIR}/data"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test_pastcast_hrrr.cmake")
        else()
            add_test(NAME cfg_${base} COMMAND WindNinja_cli ${PROJECT_BINARY_DIR}/autotest/config/pass/${base}/${base}.cfg
                     WORKING_DIRECTORY ${PROJECT_BINARY_DIR}/autotest/config/pass/${base})
        endif()
        set_tests_properties(cfg_${base} PROPERTIES ENVIRONMENT
                             "WINDNINJA_DATA=${PROJECT_SOURCE_DIR}/data")
        if(base MATCHES "^(nomads_|ucar_|mesonet_|pastcast_|wx1_)")
            set_property(TEST cfg_${base} APPEND PROPERTY LABELS network)
        endif()
        if(base IN_LIST excluded_services)
            set_property(TEST cfg_${base} APPEND PROPERTY LABELS excluded_service)
        endif()
        message(STATUS "Adding CLI test cfg_${base} for ${cfgtest}")
    endforeach(cfgtest ${cfgtests})
    set_property(TEST cfg_domain_avg_config APPEND PROPERTY LABELS solver)
endif(RUN_CFG_TESTS)


if(NINJA_GUI)
    add_subdirectory(gui)
endif()
