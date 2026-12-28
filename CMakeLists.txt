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

cmake_minimum_required (VERSION 3.16)

option(USE_VCPKG_MANIFEST "Use vcpkg manifest mode" ON)

if(NOT USE_VCPKG_MANIFEST)
    set(VCPKG_MANIFEST_MODE OFF CACHE BOOL "Disable vcpkg manifest mode" FORCE)
else()
    # Check if the user is using VCPKG on Windows
    if(WIN32)
        if(NOT DEFINED CMAKE_TOOLCHAIN_FILE OR NOT CMAKE_TOOLCHAIN_FILE MATCHES "vcpkg.cmake")
            message(FATAL_ERROR
                "WindNinja requires the Visual C++ Package Manager VCPKG.\n"
            )
        endif()
    endif(WIN32)
endif()


if(DEFINED CMAKE_PROJECT_INCLUDE_BEFORE AND
   NOT EXISTS "${CMAKE_PROJECT_INCLUDE_BEFORE}")
  unset(CMAKE_PROJECT_INCLUDE_BEFORE CACHE)
endif()

project(WindNinja)

# Set C++ version for CMake
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED on)

# Needed for FindNetCDF and GET_DATE()
set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} "${CMAKE_SOURCE_DIR}/cmake/Modules/")

# Generate a current version file derived from VERSION
file(READ ${CMAKE_SOURCE_DIR}/VERSION V)
string(REPLACE "\n" "" V ${V})
if(V)
    string(REPLACE "." ";" VLIST ${V})
    list(LENGTH VLIST VCOUNT)
    if(VCOUNT GREATER 0)
        list(GET VLIST 0 VER_MAJ)
    endif(VCOUNT GREATER 0)
    if(VCOUNT GREATER 1)
        list(GET VLIST 1 VER_MIN)
    endif(VCOUNT GREATER 1)
    if(VCOUNT GREATER 2)
        list(GET VLIST 2 VER_PATCH)
    endif(VCOUNT GREATER 2)
endif(V)
if(NOT GITCOMMAND)
    set(GIT_EXE git)
else(NOT GITCOMMAND)
    set(GIT_EXE ${GITCOMMAND})
endif(NOT GITCOMMAND)
execute_process(COMMAND ${GIT_EXE} "rev-parse" "HEAD"
                WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
                RESULT_VARIABLE GIT_RC
                OUTPUT_VARIABLE SCM_REV)
if(GIT_RC)
    message(STATUS "Could not find git to set the NINJA_SCM_REVISION var, please set it")
    set(SCM_REV "NOT set")
endif(GIT_RC)
string(REPLACE "\n" "" SCM_REV ${SCM_REV})

if(NOT SKIP_GETDATE)
    string(TIMESTAMP DATE "%Y/%m/%d")
else()
    set(DATE "1970/01/01")
endif()

set(VER_STR ${VER_MAJ}.${VER_MIN}.${VER_PATCH})
configure_file(${PROJECT_SOURCE_DIR}/src/ninja_version.h.in
               ${PROJECT_BINARY_DIR}/ninja_version.h)
include_directories(${PROJECT_BINARY_DIR})
set(WINDNINJA_VERSION ${VER_STR})
set(WINDNINJA_VERSION_NAME WindNinja-${VER_STR})
message(STATUS "VERSION: ${VER_STR}")
message(STATUS "PKG VERSION: ${WINDNINJA_VERSION_NAME}")

# Find Dependencies: VCPKG for Windows and ATP for Linux
if(MSVC)
    find_package(shapelib CONFIG REQUIRED)
    find_package(GDAL CONFIG REQUIRED)
    find_package(netCDF CONFIG REQUIRED)
    find_package(Boost REQUIRED COMPONENTS date_time program_options unit_test_framework)
    set(GDAL_LIBRARY GDAL::GDAL)
    set(SHAPELIB_LIBRARY shapelib::shp)
    set(NETCDF_LIBRARIES_C netCDF::netcdf)
    set(Boost_DEBUG OFF)
    set(Boost_USE_STATIC_LIBS ON)
    set(Boost_USE_MULTITHREAD OFF)
else()
    find_package(shapelib CONFIG QUIET)
    if(shapelib_FOUND)
        set(SHAPELIB_LIBRARY shapelib::shp)
    else()        
        find_package(PkgConfig REQUIRED)
        pkg_check_modules(SHAPELIB REQUIRED IMPORTED_TARGET shapelib)
        set(SHAPELIB_LIBRARY PkgConfig::SHAPELIB)
    endif()
    set(Boost_DEBUG OFF)
    set(Boost_USE_STATIC_LIBS OFF)
    set(Boost_USE_MULTITHREAD OFF)
    find_package(Boost 1.41.1 COMPONENTS date_time program_options unit_test_framework REQUIRED)
    find_package(netCDF REQUIRED)   
    set(NETCDF_LIBRARIES_C netCDF::netcdf)
    find_package(GDAL REQUIRED)
endif(MSVC)

option(FIRELAB_PACKAGE "Embed Firelab installer credentials" OFF)
set(FIRELAB_KEY_DIR "" CACHE PATH "Directory of Firelab installer keys, one file per setting")
mark_as_advanced(FIRELAB_PACKAGE FIRELAB_KEY_DIR)

if(FIRELAB_PACKAGE)
    foreach(key IN ITEMS NINJA_CLI_SRTM_API_KEY NINJA_GUI_SRTM_API_KEY GS_SECRET_ACCESS_KEY GS_ACCESS_KEY_ID)
        if(FIRELAB_KEY_DIR)
            file(READ "${FIRELAB_KEY_DIR}/${key}" ${key})
        else()
            set(${key} "" CACHE STRING "Firelab installer ${key}")
            mark_as_advanced(${key})
        endif()
        string(STRIP "${${key}}" ${key})
        if("${${key}}" MATCHES "[\r\n]" OR (FIRELAB_KEY_DIR AND "${${key}}" STREQUAL ""))
            message(FATAL_ERROR "Invalid Firelab installer setting: ${key}")
        endif()
        string(REPLACE "\\" "\\\\" ${key} "${${key}}")
    endforeach()
    configure_file(src/ninja/firelab_keys.h.in firelab_keys.h @ONLY ESCAPE_QUOTES)
    if(WIN32)
        add_compile_definitions(FIRELAB_PACKAGE)
    endif()
endif()

# Ninja executables
option(NINJA_GUI "Build Qt GUI" ON)
option(NINJA_CLI "Build Command Line Interface" ON)

# Weather related options
option(WITH_NOMADS_SUPPORT "Use NOMADS server support" ON)
if(WITH_NOMADS_SUPPORT)
    add_definitions(-DWITH_NOMADS_SUPPORT)
endif(WITH_NOMADS_SUPPORT)

if(WITH_NOMADS_SUPPORT)
    include(CheckFunctionExists)
    CHECK_FUNCTION_EXISTS(timegm HAVE_TIMEGM)
    if(NOT HAVE_TIMEGM)
        add_definitions(-DUSE_INTERNAL_TIME_GM)
    endif(NOT HAVE_TIMEGM)

    option(NOMADS_USE_VSI_READ "Use VSI*L api instead of CPLHTTPFetch" OFF)
    if(NOMADS_USE_VSI_READ)
        add_definitions(-DNOMADS_USE_VSI_READ)
    endif(NOMADS_USE_VSI_READ)

    option(NOMADS_RTMA "Enable the RTMA forecasts" OFF)
    if(NOMADS_RTMA)
        add_definitions(-DNOMADS_RTMA)
    endif(NOMADS_RTMA)

    option(NOMADS_EXPER_FORECASTS "Enable NARRE and NEST forecasts." OFF)
    if(NOMADS_EXPER_FORECASTS)
        add_definitions(-DNOMADS_EXPER_FORECASTS)
    endif(NOMADS_EXPER_FORECASTS)

    option(NOMADS_ENABLE_ASYNC "Enable multi-threading for NOMADS download" ON)
    if(NOMADS_ENABLE_ASYNC)
        add_definitions(-DNOMADS_ENABLE_ASYNC)
    endif(NOMADS_ENABLE_ASYNC)

    option(NOMADS_USE_IP "Use the ip address for the nomads server, not a host" OFF)
    if(NOMADS_USE_IP)
        add_definitions(-DNOMADS_USE_IP)
    endif(NOMADS_USE_IP)

    option(NOMADS_ENABLE_3D "Enable 3d initialization using NOMADS data." OFF)
    if(NOMADS_ENABLE_3D)
        add_definitions(-DNOMADS_ENABLE_3D)
    endif(NOMADS_ENABLE_3D)

    option(NOMADS_INTERNAL_VRT "Use an internal copy of GDALAutoCreateVRT that allows for band subsetting" OFF)
    if(NOMADS_INTERNAL_VRT)
        add_definitions(-DNOMADS_INTERNAL_VRT)
    endif(NOMADS_INTERNAL_VRT)
endif(WITH_NOMADS_SUPPORT)

option(DISABLE_THREDDS_UPDATE "Don't connect to server for thredds updates" OFF)
if(DISABLE_THREDDS_UPDATE)
    add_definitions(-DDISABLE_THREDDS_UPDATE)
endif(DISABLE_THREDDS_UPDATE)

# Surface related options
option(ENABLE_GMTED "Try to use the GMTED data for DEM fetching" ON)
if(ENABLE_GMTED)
    add_definitions(-DHAVE_GMTED)
endif(ENABLE_GMTED)

option(WITH_LCP_CLIENT "Allow LCP downloading" ON)
if(WITH_LCP_CLIENT)
    # A legacy FIRELAB_PACKAGE build may leave LF_PRIORITY_CODE cached.
    # Standard builds use only an explicitly configured installer file.
    set(LF_PRIORITY_CODE_FILE "" CACHE FILEPATH "File containing the LANDFIRE installer priority code")
    mark_as_advanced(LF_PRIORITY_CODE_FILE)
    set(lf_code "")
    if(FIRELAB_PACKAGE AND FIRELAB_KEY_DIR)
        file(READ "${FIRELAB_KEY_DIR}/LF_PRIORITY_CODE" lf_code)
    elseif(LF_PRIORITY_CODE_FILE)
        file(READ "${LF_PRIORITY_CODE_FILE}" lf_code)
    elseif(FIRELAB_PACKAGE)
        set(lf_code "${LF_PRIORITY_CODE}")
    endif()
    string(STRIP "${lf_code}" lf_code)
    if(FIRELAB_PACKAGE AND FIRELAB_KEY_DIR AND lf_code STREQUAL "")
        message(FATAL_ERROR "Missing Firelab installer setting: LF_PRIORITY_CODE")
    endif()
    if(lf_code MATCHES "[\r\n]")
        message(FATAL_ERROR "LANDFIRE priority code must be a single line")
    endif()
    string(REPLACE "\\" "\\\\" lf_code "${lf_code}")
    configure_file(src/ninja/landfire_priority.h.in landfire_priority.h @ONLY ESCAPE_QUOTES)
    add_definitions(-DWITH_LCP_CLIENT)
endif(WITH_LCP_CLIENT)

# Disable for exception handling in the GUI and CLI
# option(C_API "Enable WindNinja C API" OFF)
# if(C_API)
#     add_definitions(-DC_API)
# endif(C_API)

# Enable phone home and message server startup
option(PHONE_HOME_QUERIES "Enable Phone Home Queries" ON)
if (PHONE_HOME_QUERIES)
    add_definitions(-DPHONE_HOME_QUERIES_ENABLED)
endif(PHONE_HOME_QUERIES)

# OpenFOAM related options
option(NINJAFOAM "Enable OpenFOAM solver" ON)

if(NINJAFOAM)
    if(NOT WIN32)
        # Find hwloc
        find_path(HWLOC_INCLUDE_DIR hwloc.h)
        find_library(HWLOC_LIBRARY hwloc)
        if(NOT HWLOC_INCLUDE_DIR)
            message(FATAL_ERROR "NINJAFOAM requires hwloc. Could not find hwloc.h")
        endif()
        if(NOT HWLOC_LIBRARY)
            message(FATAL_ERROR "NINJAFOAM requires hwloc. Could not find the hwloc library.")
        endif()
    endif()
else(NINJAFOAM)
    unset(HWLOC_INCLUDE_DIR CACHE)
    unset(HWLOC_LIBRARY CACHE)
endif(NINJAFOAM)

if(NINJAFOAM)
    add_compile_definitions(NINJAFOAM)
    if(WIN32 AND (FIRELAB_PACKAGE OR FOAM_MINGW_PATH))
        find_path(FOAM_MINGW_PATH NAMES platforms/linux64mingw-w64DPOpt/bin/simpleFoam.exe
                  PATH_SUFFIXES OpenFOAM-2.2.x
                  DOC "Root of the cross-compiled OpenFOAM installation")
        if(NOT EXISTS "${FOAM_MINGW_PATH}/etc/controlDict" OR
           NOT EXISTS "${FOAM_MINGW_PATH}/platforms/linux64mingw-w64DPOpt/bin/simpleFoam.exe")
            message(FATAL_ERROR "Set FOAM_MINGW_PATH to the extracted OpenFOAM-2.2.x directory")
        endif()
        add_compile_definitions(WINDNINJA_BUNDLED_OPENFOAM)
    endif()
endif()

# Miscellaneous options
option(NINJA_SPEED_TESTING "Enable initialization speed dampening" OFF)
if(NINJA_SPEED_TESTING)
    add_definitions(-DNINJA_SPEED_TESTING)
endif(NINJA_SPEED_TESTING)

option(FRICTION_VELOCITY "Enable friction velocity calculations" OFF)
if(FRICTION_VELOCITY)
    add_definitions(-DFRICTION_VELOCITY)
endif(FRICTION_VELOCITY)

option(EMISSIONS "Enable emissions model" OFF)
if(EMISSIONS)
    add_definitions(-DEMISSIONS)
    set(FRICTION_VELOCITY ON CACHE BOOL "Enable friction velocity calculations" FORCE)
endif(EMISSIONS)

option(MOBILE_APP "Enable optoins for mobile app" OFF)
if(MOBILE_APP)
    add_definitions(-DMOBILE_APP)
endif(MOBILE_APP)

option(OPENMP_SUPPORT "Build with OpenMP support" ON)

if(OPENMP_SUPPORT)
    if(MSVC)
        set(WINDNINJA_LIBOMP_ROOT "" CACHE PATH "Install prefix of upstream LLVM OpenMP")
        if(WINDNINJA_LIBOMP_ROOT)
            # Link the import library built with the DLL we ship. Never search
            # Visual Studio's library directories for a packaged runtime.
            set(omp_lib "${WINDNINJA_LIBOMP_ROOT}/lib/libomp.lib")
            set(omp_dll "${WINDNINJA_LIBOMP_ROOT}/bin/libomp.dll")
            if(NOT EXISTS "${omp_lib}" OR NOT EXISTS "${omp_dll}")
                message(FATAL_ERROR "Incomplete upstream LLVM runtime in ${WINDNINJA_LIBOMP_ROOT}")
            endif()
            install(FILES "${omp_dll}" DESTINATION bin COMPONENT apps)
            install(FILES "${WINDNINJA_LIBOMP_ROOT}/LICENSE.TXT"
                    DESTINATION share/windninja/licenses/llvm-openmp COMPONENT apps)
        else()
            find_library(OpenMP_libomp_LIBRARY NAMES libomp omp)
            set(omp_lib "${OpenMP_libomp_LIBRARY}")
            if(NOT omp_lib)
                message(FATAL_ERROR "LLVM OpenMP runtime (libomp) not found")
            endif()
        endif()
        add_library(OpenMP::OpenMP_CXX UNKNOWN IMPORTED)
        set_target_properties(OpenMP::OpenMP_CXX PROPERTIES
            IMPORTED_LOCATION "${omp_lib}"
            INTERFACE_COMPILE_OPTIONS "/openmp:llvm"
        )
        set(OpenMP_CXX_FOUND TRUE)
        set(OpenMP_FOUND TRUE)
        message(STATUS "Using LLVM OpenMP: ${omp_lib}")
    else()
        find_package(OpenMP REQUIRED COMPONENTS CXX)
    endif()

    if(OpenMP_FOUND)
        message(STATUS "Using system OpenMP")
    else()
        message(STATUS "OpenMP could not be found, disabling support")
        set(OPENMP_SUPPORT=OFF)
    endif()
endif()

option(MAKE_DOCS "Build pdf documents using LaTeX" OFF)
if(MAKE_DOCS)
    add_subdirectory(doc)
endif(MAKE_DOCS)

option(SUPRESS_WARNINGS "Supress known compiler warnings that don't seem to affect the build" OFF)

option(VERBOSE_WARNINGS "Show lots of warnings, supercedes SUPPRESS_WARNINGS" OFF)
if(VERBOSE_WARNINGS)
    if(MSVC)
        set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} ")
    else(MSVC)
        set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra")
    endif(MSVC)
else(VERBOSE_WARNINGS)
    if(SUPRESS_WARNINGS)
        if(MSVC)
            add_definitions(-D_CRT_SECURE_NO_WARNINGS)
        else(MSVC)
            set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -w")
            set(GDAL_SYSTEM_INCLUDE "SYSTEM")
        endif(MSVC)
    endif(SUPRESS_WARNINGS)
endif(VERBOSE_WARNINGS)
if(NOT MSVC)
    if(NOT "${CMAKE_CXX_COMPILER_ID}" STREQUAL "Clang")
        set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fpermissive")
    endif(NOT "${CMAKE_CXX_COMPILER_ID}" STREQUAL "Clang")
endif(NOT MSVC)

if(NOT WIN32)
    option(ENABLE_PROFILER "Write gprof data on execution" OFF)
    if(ENABLE_PROFILER)
        set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -pg")
        set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -pg")
    endif(ENABLE_PROFILER)
endif(NOT WIN32)

# Optional utilities
option(BUILD_FETCH_DEM "Build a standalone command line interface DEM utility" OFF)

option(BUILD_STL_CONVERTER "Build a standalone command line interface for STL file conversions" OFF )

option(BUILD_CONVERT_OUTPUT "Build a standalone command line interface for xyz file conversions" OFF )

option(BUILD_WRF_TO_KMZ "Build a standalone command line interface for converting WRF output to kmz" OFF )
mark_as_advanced(BUILD_WRF_TO_KMZ)

option(BUILD_HRRR_TO_KMZ "Build a standalone command line interface for converting hrrr output runs to kmz, without running full WindNinja" OFF )
mark_as_advanced(BUILD_HRRR_TO_KMZ)

option(BUILD_SLOPE_ASPECT_GRID "Build an application for building slope and aspect grids from a dem" OFF)
mark_as_advanced(BUILD_SLOPE_ASPECT_GRID)

option(BUILD_FLOW_SEPARATION_GRID "Build an application for building flow separation" OFF)
mark_as_advanced(BUILD_FLOW_SEPARATION_GRID)

option(BUILD_SOLAR_GRID "Build a application for building solar grids" OFF)
mark_as_advanced(BUILD_SOLAR_GRID)

option(BUILD_SURFACE_INPUT_NODATA_FILLER "Build an application for filling input surface no data values" ON)
mark_as_advanced(BUILD_SURFACE_INPUT_NODATA_FILLER)

option(NINJA_GDAL_OUTPUT "allow experimental output formats from GDAL" OFF)
mark_as_advanced(NINJA_GDAL_OUTPUT)
if(NINJA_GDAL_OUTPUT)
  add_definitions(-DNINJA_GDAL_OUTPUT)
endif()

# Recurse into subdirectories
add_subdirectory(src)

if(BUILD_TESTING)
    add_definitions(-DNINJA_BUILD_TESTING)
    add_custom_target(check COMMAND ${CMAKE_CTEST_COMMAND})
endif(BUILD_TESTING)
option(RUN_SLOW_TESTS "Run slower tests, such as srtm fetching" OFF)
option(RUN_CFG_TESTS "Run the cfg file tests in autotest/cfg OFF")
if(BUILD_TESTING)
    add_subdirectory(autotest)
endif(BUILD_TESTING)

IF(NINJA_GUI)
	# Add the resource files for the .exe icon
	if (MSVC)
    		target_sources(WindNinja PRIVATE ${PROJECT_SOURCE_DIR}/wn-ms-resource.rc)
	endif()

	# Run windeployqt6.exe to provide all QT related DLLs
	if(MSVC)
    	find_program(WINDEPLOYQT_EXE
        	NAMES windeployqt6 windeployqt
        	HINTS "${Qt6_DIR}/../../../bin"
        	REQUIRED
    	)

    	add_custom_target(deploy_windninja ALL
        	COMMAND "${WINDEPLOYQT_EXE}"
                	"$<TARGET_FILE:WindNinja>"
        	DEPENDS WindNinja
    	)
	endif()
ENDIF(NINJA_GUI)

# Package related options and settings.
option(PACKAGE_DEBUG "Show some information about the package" OFF)
mark_as_advanced(PACKAGE_DEBUG)

if(CMAKE_SIZEOF_VOID_P MATCHES "8")
    set(BUILD_64 TRUE)
    add_definitions(-DNINJA_64BIT=1)
    if(PACKAGE_DEBUG)
        message(STATUS "Building 64-bit installer")
    endif(PACKAGE_DEBUG)
endif(CMAKE_SIZEOF_VOID_P MATCHES "8")

if(NOT CMAKE_BUILD_TYPE AND NOT MSVC_IDE)
    set(CMAKE_BUILD_TYPE "debug")
endif(NOT CMAKE_BUILD_TYPE AND NOT MSVC_IDE)

if(MSVC AND FIRELAB_PACKAGE AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "release")
endif(MSVC AND FIRELAB_PACKAGE AND NOT CMAKE_BUILD_TYPE)
STRING(TOLOWER ${CMAKE_BUILD_TYPE} BUILD_TYPE)

option(VERBOSE_CMAKE "Show system information gathered by cmake, useful for debugging" OFF)
if(VERBOSE_CMAKE)
    include(CMakePrintSystemInformation)
endif(VERBOSE_CMAKE)

option(FIRE_BEHAVIOR_DATA_INSTALL "Install only files necessary for FireBehaviorModels" OFF)

IF(NOT FIRE_BEHAVIOR_DATA_INSTALL)
# Install DEM and configuration files
set(etc_files
	${PROJECT_SOURCE_DIR}/data/missoula_valley.tif
	${PROJECT_SOURCE_DIR}/data/example_lcp.tif
	${PROJECT_SOURCE_DIR}/data/cli_domainAverage.cfg
	${PROJECT_SOURCE_DIR}/data/cli_domainAverage_diurnal.cfg
	${PROJECT_SOURCE_DIR}/data/cli_pointInitialization_diurnal.cfg
	${PROJECT_SOURCE_DIR}/data/cli_wxModelInitialization_diurnal.cfg
	${PROJECT_SOURCE_DIR}/data/cli_momentumSolver_diurnal.cfg
)
install(FILES ${etc_files}
	DESTINATION etc/windninja/example-files
		COMPONENT apps)


# Install wxstation current files (add weather station files to example files)
set(wx_station_current_files
	${PROJECT_SOURCE_DIR}/data/WXSTATIONS-2018-06-25-1237-missoula_valley/missoula_valley_stations_4.csv
	${PROJECT_SOURCE_DIR}/data/WXSTATIONS-2018-06-25-1237-missoula_valley/KMSO-2018-06-25_1237-0.csv
	${PROJECT_SOURCE_DIR}/data/WXSTATIONS-2018-06-25-1237-missoula_valley/PNTM8-2018-06-25_1237-2.csv
	${PROJECT_SOURCE_DIR}/data/WXSTATIONS-2018-06-25-1237-missoula_valley/TR266-2018-06-25_1237-3.csv
	${PROJECT_SOURCE_DIR}/data/WXSTATIONS-2018-06-25-1237-missoula_valley/TS934-2018-06-25_1237-1.csv
)
install(FILES ${wx_station_current_files}
	DESTINATION etc/windninja/example-files/WXSTATIONS-2018-06-25-1237-missoula_valley
		COMPONENT apps)


# Install wxstation files (add weather station time series files)
set(wx_station_ts_files
	${PROJECT_SOURCE_DIR}/data/WXSTATIONS-MDT-2018-06-20-2128-2018-06-21-2128-missoula_valley/missoula_valley_stations_4.csv
	${PROJECT_SOURCE_DIR}/data/WXSTATIONS-MDT-2018-06-20-2128-2018-06-21-2128-missoula_valley/KMSO-MDT-2018-06-20_2128-2018-06-21_2128-0.csv
	${PROJECT_SOURCE_DIR}/data/WXSTATIONS-MDT-2018-06-20-2128-2018-06-21-2128-missoula_valley/PNTM8-MDT-2018-06-20_2128-2018-06-21_2128-2.csv
	${PROJECT_SOURCE_DIR}/data/WXSTATIONS-MDT-2018-06-20-2128-2018-06-21-2128-missoula_valley/TR266-MDT-2018-06-20_2128-2018-06-21_2128-3.csv
	${PROJECT_SOURCE_DIR}/data/WXSTATIONS-MDT-2018-06-20-2128-2018-06-21-2128-missoula_valley/TS934-MDT-2018-06-20_2128-2018-06-21_2128-1.csv
)
install(FILES ${wx_station_ts_files}
	DESTINATION etc/windninja/example-files/WXSTATIONS-MDT-2018-06-20-2128-2018-06-21-2128-missoula_valley
		COMPONENT apps)
ENDIF(NOT FIRE_BEHAVIOR_DATA_INSTALL)

# Install all share files
if(FIRE_BEHAVIOR_DATA_INSTALL)
    set(share_files
	${PROJECT_SOURCE_DIR}/data/date_time_zonespec.csv
	${PROJECT_SOURCE_DIR}/data/tz_world.zip
    )
else()
    set(share_files
	    ${PROJECT_SOURCE_DIR}/data/date_time_zonespec.csv
	    ${PROJECT_SOURCE_DIR}/data/config_options.csv
	    ${PROJECT_SOURCE_DIR}/data/tz_world.zip
	    ${PROJECT_SOURCE_DIR}/data/landfire.zip
	    ${PROJECT_SOURCE_DIR}/data/thredds.csv
	    ${PROJECT_SOURCE_DIR}/data/surface_data.zip
	    ${PROJECT_SOURCE_DIR}/data/srtm_region.geojson
	    ${PROJECT_SOURCE_DIR}/data/us_srtm_region.dbf
	    ${PROJECT_SOURCE_DIR}/data/us_srtm_region.prj
	    ${PROJECT_SOURCE_DIR}/data/us_srtm_region.shp
	    ${PROJECT_SOURCE_DIR}/data/us_srtm_region.shx
    )
endif(FIRE_BEHAVIOR_DATA_INSTALL)

install(FILES ${share_files}
	DESTINATION share/windninja
		COMPONENT apps)

if(NOT FIRE_BEHAVIOR_DATA_INSTALL)
# Install all documentation files
set(doc_files
	${PROJECT_SOURCE_DIR}/doc/tutorials/CLI_instructions/CLI_instructions.pdf
	${PROJECT_SOURCE_DIR}/doc/tutorials/displaying_wind_vectors_in_ArcGIS_Pro/displaying_wind_vectors_in_ArcGIS_Pro.pdf
	${PROJECT_SOURCE_DIR}/doc/tutorials/download_elevation_file/download_elevation_file.pdf
	${PROJECT_SOURCE_DIR}/doc/tutorials/fetch_dem_instructions/fetch_dem_instructions.pdf
)
install(FILES ${doc_files}
	DESTINATION share/windninja/doc
	COMPONENT apps)

# Install all tutorial files
set(tutorial_files
	${PROJECT_SOURCE_DIR}/doc/tutorials/tutorial_1/WindNinja_tutorial1.pdf
	${PROJECT_SOURCE_DIR}/doc/tutorials/tutorial_2/WindNinja_tutorial2.pdf
	${PROJECT_SOURCE_DIR}/doc/tutorials/tutorial_3/WindNinja_tutorial3.pdf
	${PROJECT_SOURCE_DIR}/doc/tutorials/tutorial_4/WindNinja_tutorial4.pdf
)
install(FILES ${tutorial_files}
	DESTINATION share/windninja/doc/tutorials
	COMPONENT apps)

# Install the ninjafoam data
if(WIN32)
    install(DIRECTORY ${PROJECT_SOURCE_DIR}/data/ninjafoam/2.2.0 DESTINATION share/windninja/ninjafoam)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    install(DIRECTORY ${PROJECT_SOURCE_DIR}/data/ninjafoam/14 DESTINATION share/windninja/ninjafoam)
    if(EXISTS "/etc/os-release")
        file(READ "/etc/os-release" OS_RELEASE_CONTENT)
        if(OS_RELEASE_CONTENT MATCHES "ID=ubuntu" AND OS_RELEASE_CONTENT MATCHES "VERSION_ID=\"?22.04\"?")
            install(DIRECTORY ${PROJECT_SOURCE_DIR}/data/ninjafoam/9 DESTINATION share/windninja/ninjafoam)
            install(DIRECTORY ${PROJECT_SOURCE_DIR}/data/ninjafoam/11 DESTINATION share/windninja/ninjafoam)
        elseif(OS_RELEASE_CONTENT MATCHES "ID=ubuntu" AND OS_RELEASE_CONTENT MATCHES "VERSION_ID=\"?24.04\"?")
            install(DIRECTORY ${PROJECT_SOURCE_DIR}/data/ninjafoam/11 DESTINATION share/windninja/ninjafoam)
        else()
			install(DIRECTORY ${PROJECT_SOURCE_DIR}/data/ninjafoam/9 DESTINATION share/windninja/ninjafoam)
			install(DIRECTORY ${PROJECT_SOURCE_DIR}/data/ninjafoam/11 DESTINATION share/windninja/ninjafoam)
        endif()
    else()
		install(DIRECTORY ${PROJECT_SOURCE_DIR}/data/ninjafoam/9 DESTINATION share/windninja/ninjafoam)
		install(DIRECTORY ${PROJECT_SOURCE_DIR}/data/ninjafoam/11 DESTINATION share/windninja/ninjafoam)
    endif()
else()
    install(DIRECTORY ${PROJECT_SOURCE_DIR}/data/ninjafoam DESTINATION share/windninja)
endif()

# We need the splash screen for pdf output
install(FILES ${PROJECT_SOURCE_DIR}/data/wn-splash.png DESTINATION share/windninja)
install(FILES ${PROJECT_SOURCE_DIR}/data/relief.xml DESTINATION share/windninja)
install(FILES ${PROJECT_SOURCE_DIR}/data/topofire_logo.png DESTINATION share/windninja)

# Installs specific to Windows NSIS installer
if(WIN32)
    # Install DLLS for WindNinja.exe to the bin directory
    install(
        DIRECTORY "${CMAKE_BINARY_DIR}/src/gui/"
        DESTINATION bin
        FILES_MATCHING
            PATTERN "*.exe"
            PATTERN "*.dll"
            PATTERN "*.pak"
            PATTERN "plugins/*"
            PATTERN "platforms/*"
            PATTERN "resources/*"
            PATTERN "translations/*"
            PATTERN "*.qm")

    # Installs GDAL data from VCPKG to the gdal-data/data directory
    install(
        DIRECTORY "${CMAKE_BINARY_DIR}/vcpkg_installed/x64-windows/share/gdal/"
        DESTINATION share/windninja/gdal-data/data
        COMPONENT apps)

    # Installs PROJ data from VCPKG to the proj-data/data directory
    install(
        DIRECTORY "${CMAKE_BINARY_DIR}/vcpkg_installed/x64-windows/share/proj/"
        DESTINATION share/windninja/proj-data/data
        COMPONENT apps)

    # Installs Boost from VCPKG to bin directory for WindNinja_cli
    get_target_property(
        BOOST_PROGRAM_OPTIONS_DLL
        Boost::program_options
        IMPORTED_LOCATION_RELEASE)
    install(
        FILES "${BOOST_PROGRAM_OPTIONS_DLL}"
        DESTINATION bin
        COMPONENT apps)

    # Installs openFOAM from the OpenFOAM-2.2.x directory
    if(NINJAFOAM AND FOAM_MINGW_PATH)
        install(DIRECTORY "${FOAM_MINGW_PATH}/etc" DESTINATION bin)
        install(DIRECTORY "${FOAM_MINGW_PATH}/platforms" DESTINATION bin)
        install(FILES "${FOAM_MINGW_PATH}/COPYING" "${FOAM_MINGW_PATH}/SOURCE.txt"
                DESTINATION share/windninja/licenses/OpenFOAM OPTIONAL)
    endif()
endif(WIN32)

set(ZIPFILES "")

if(BUILD_TYPE MATCHES "debug")
    if(PACKAGE_DEBUG)
        message(STATUS "Copying boost date time file into build/src/gui and build/src/cli")
    endif(PACKAGE_DEBUG)
    file(COPY "${PROJECT_SOURCE_DIR}/data/date_time_zonespec.csv" DESTINATION "${PROJECT_BINARY_DIR}/src/gui/qt6")
    file(COPY "${PROJECT_SOURCE_DIR}/data/date_time_zonespec.csv" DESTINATION "${PROJECT_BINARY_DIR}/src/cli")
endif(BUILD_TYPE MATCHES "debug")

# CPack related scripting
include(InstallRequiredSystemLibraries)
set(CPACK_NSIS_PACKAGE_NAME ${WINDNINJA_VERSION_NAME})
set(CPACK_RESOURCE_FILE_LICENSE "${PROJECT_SOURCE_DIR}/LICENSE")
# version
set(CPACK_VERSION_MAJOR ${VER_MAJ})
set(CPACK_VERSION_MINOR ${VER_MIN})
set(CPACK_VERSION_PATCH ${VER_PATCH})
set(CPACK_PACKAGE_VERSION ${WINDNINJA_VERSION})

if(WIN32 AND NINJAFOAM AND FOAM_MINGW_PATH)
    set(OPENFOAM_VC10_REDIST "" CACHE FILEPATH "Microsoft VC++ 2010 SP1 x64 redistributable")
    if(OPENFOAM_VC10_REDIST)
        file(SHA256 "${OPENFOAM_VC10_REDIST}" vc10_hash)
        if(NOT vc10_hash STREQUAL "f3b7a76d84d23f91957aa18456a14b4e90609e4ce8194c5653384ed38dada6f3")
            message(FATAL_ERROR "Unexpected VC++ 2010 SP1 x64 redistributable checksum")
        endif()
        # The 32-bit NSIS installer must check the native 64-bit system directory.
        # Even serial OpenFOAM loads msmpi64.dll, which imports MSVCR100.dll.
        install(PROGRAMS "${OPENFOAM_VC10_REDIST}" DESTINATION redist
                RENAME vcredist_x64.exe COMPONENT apps)
        set(CPACK_NSIS_EXTRA_INSTALL_COMMANDS "
            IfFileExists '$WINDIR\\\\Sysnative\\\\msvcr100.dll' vc10_done
            DetailPrint 'Installing Microsoft Visual C++ 2010 SP1 x64 runtime'
            ClearErrors
            ExecWait '\\\"$INSTDIR\\\\redist\\\\vcredist_x64.exe\\\" /q /norestart' $0
            IfErrors vc10_failed
            StrCmp $0 0 vc10_done
            StrCmp $0 3010 0 vc10_failed
            SetRebootFlag true
            Goto vc10_done
          vc10_failed:
            Abort 'Microsoft Visual C++ 2010 SP1 x64 runtime installation failed ($0)'
          vc10_done:
        ")
    endif()
endif()

set(CPACK_NSIS_INSTALL_ROOT "C:")
CMAKE_POLICY(PUSH)
set(CPACK_PACKAGE_INSTALL_DIRECTORY "WindNinja\\\\${WINDNINJA_VERSION_NAME}")
set(CPACK_PACKAGE_INSTALL_REGISTRY_KEY "WindNinja\\\\${WINDNINJA_VERSION_NAME}")
CMAKE_POLICY(POP)
set(CPACK_NSIS_DISPLAY_NAME "WindNinja\\\\${WINDNINJA_VERSION_NAME}")
set(CPACK_NSIS_INSTALLED_ICON_NAME "${PROJECT_SOURCE_DIR}/images/icons/wn-desktop.ico")

set(CPACK_CREATE_DESKTOP_LINKS WindNinja)
set(CPACK_NSIS_MODifY_PATH WindNinja)

set(CPACK_PACKAGE_EXECUTABLES "WindNinja" ${WINDNINJA_VERSION_NAME})
set(CPACK_NSIS_CREATE_ICONS_EXTRA "
CreateDirectory \\\"$SMPROGRAMS\\\\$STARTMENU_FOLDER\\\\Tutorials\\\"
CreateDirectory \\\"$SMPROGRAMS\\\\$STARTMENU_FOLDER\\\\Documents\\\"
CreateShortCut \\\"$SMPROGRAMS\\\\$STARTMENU_FOLDER\\\\Tutorials\\\\Tutorial 1.lnk\\\"  \\\"$INSTDIR\\\\share\\\\windninja\\\\doc\\\\tutorials\\\\WindNinja_Tutorial1.pdf\\\"
CreateShortCut \\\"$SMPROGRAMS\\\\$STARTMENU_FOLDER\\\\Tutorials\\\\Tutorial 2.lnk\\\"  \\\"$INSTDIR\\\\share\\\\windninja\\\\doc\\\\tutorials\\\\WindNinja_Tutorial2.pdf\\\"
CreateShortCut \\\"$SMPROGRAMS\\\\$STARTMENU_FOLDER\\\\Tutorials\\\\Tutorial 3.lnk\\\"  \\\"$INSTDIR\\\\share\\\\windninja\\\\doc\\\\tutorials\\\\WindNinja_Tutorial3.pdf\\\"
CreateShortCut \\\"$SMPROGRAMS\\\\$STARTMENU_FOLDER\\\\Tutorials\\\\Tutorial 4.lnk\\\"  \\\"$INSTDIR\\\\share\\\\windninja\\\\doc\\\\tutorials\\\\WindNinja_Tutorial4.pdf\\\"
CreateShortCut \\\"$SMPROGRAMS\\\\$STARTMENU_FOLDER\\\\Documents\\\\CLI Instructions.lnk\\\"  \\\"$INSTDIR\\\\share\\\\windninja\\\\doc\\\\CLI_instructions.pdf\\\"
CreateShortCut \\\"$SMPROGRAMS\\\\$STARTMENU_FOLDER\\\\Documents\\\\ArcMap Instructions.lnk\\\"  \\\"$INSTDIR\\\\share\\\\windninja\\\\doc\\\\Displaying_wind_vectors_in_ArcMap.pdf\\\"
CreateShortCut \\\"$SMPROGRAMS\\\\$STARTMENU_FOLDER\\\\Documents\\\\DEM Download Instructions.lnk\\\" \\\"$INSTDIR\\\\share\\\\windninja\\\\doc\\\\download_elevation_file.pdf\\\"
CreateShortCut \\\"$SMPROGRAMS\\\\$STARTMENU_FOLDER\\\\Example Files.lnk\\\" \\\"$INSTDIR\\\\etc\\\\windninja\\\\example-files\\\" ")

set(CPACK_NSIS_DELETE_ICONS_EXTRA "
Delete \\\"$SMPROGRAMS\\\\$MUI_TEMP\\\\Tutorials\\\\Tutorial 1.lnk\\\"
Delete \\\"$SMPROGRAMS\\\\$MUI_TEMP\\\\Tutorials\\\\Tutorial 2.lnk\\\"
Delete \\\"$SMPROGRAMS\\\\$MUI_TEMP\\\\Tutorials\\\\Tutorial 3.lnk\\\"
Delete \\\"$SMPROGRAMS\\\\$MUI_TEMP\\\\Tutorials\\\\Tutorial 4.lnk\\\"
Delete \\\"$SMPROGRAMS\\\\$MUI_TEMP\\\\Documents\\\\CLI Instructions.lnk\\\"
Delete \\\"$SMPROGRAMS\\\\$MUI_TEMP\\\\Documents\\\\ArcMap Instructions.lnk\\\"
Delete \\\"$SMPROGRAMS\\\\$MUI_TEMP\\\\Documents\\\\DEM Download Instructions.lnk\\\"
Delete \\\"$SMPROGRAMS\\\\$MUI_TEMP\\\\Example Files.lnk\\\"
RMDir \\\"$SMPROGRAMS\\\\$MUI_TEMP\\\\Tutorials\\\"
RMDir \\\"$SMPROGRAMS\\\\$MUI_TEMP\\\\Documents\\\" ")

set(CPACK_COMPONENT_APPS_REQUIRED TRUE)
set(CPACK_COMPONENT_LIBS_HIDDEN TRUE)
set(CPACK_COMPONENT_LIBS_DISABLED TRUE)
set(CPACK_COMPONENT_INCLUDES_HIDDEN TRUE)
set(CPACK_COMPONENT_INCLUDES_DISABLED TRUE)

# CPack call
include(CPack)
include(CTest)

# CPack Groupings
CPACK_ADD_COMPONENT(apps
                    DISPLAY_NAME "WindNinja"
                    DESCRIPTION "WindNinja binaries and documentation"
                    GROUP Application)

CPACK_ADD_COMPONENT(libs
                    DISPLAY_NAME "WindNinja Libraries"
                    DESCRIPTION "Development libraries")

CPACK_ADD_COMPONENT(includes
                    DISPLAY_NAME "WindNinja Headers"
                    DESCRIPTION "Development include files")
endif(NOT FIRE_BEHAVIOR_DATA_INSTALL)
