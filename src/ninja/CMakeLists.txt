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

if (APPLE)
    set(CMAKE_MACOSX_RPATH OFF)
endif (APPLE)


set(NINJA_INCLUDES ${NETCDF_INCLUDES}
                   ${GDAL_SYSTEM_INCLUDE} ${GDAL_INCLUDE_DIR}
                   ${CURL_INCLUDE_DIRS}
                   ${Boost_INCLUDE_DIRS}
                   ${PROJECT_SOURCE_DIR}/src)

if(NINJAFOAM)
    if(NOT WIN32)
        set(NINJA_INCLUDES ${NINJA_INCLUDES}
                           ${HWLOC_INCLUDE_DIR})
    endif()
endif(NINJAFOAM)

set(NINJA_SOURCES air.cpp
                  ascii_grid.cpp
                  Array2D.cpp
                  Aspect.cpp
                  callbackFunctions.h
                  cellDiurnal.cpp
                  cli.cpp
                  domainAverageInitialization.cpp
                  dust.cpp
                  EasyBMP.cpp
                  EasyBMP_Font.cpp
                  EasyBMP_Geometry.cpp
                  element.cpp
                  Elevation.cpp
                  farsiteAtm.cpp
                  fetch_factory.cpp
                  flowSeparation.cpp
                  fluid.cpp
                  frictionVelocity.cpp
                  gdal_fetch.cpp
                  gdal_output.cpp
                  gdal_util.cpp
                  genericSurfInitialization.cpp
                  griddedInitialization.cpp
                  initialize.cpp
                  initializationFactory.cpp
                  KmlVector.cpp
                  LineStyle.cpp
                  mesh.cpp
                  landfireclient.cpp
                  ncepGfsSurfInitialization.cpp
                  ncepNamAlaskaSurfInitialization.cpp
                  ncepNamSurfInitialization.cpp
                  ncepNamGrib2SurfInitialization.cpp
                  ncepHrrrSurfInitialization.cpp
                  ncepNdfdInitialization.cpp
                  ncepRapSurfInitialization.cpp
                  wrfSurfInitialization.cpp
                  wrf3dInitialization.cpp
                  ninja_conv.cpp
                  ninjaArmy.cpp
                  ninjaCom.cpp
                  ninja.cpp
                  ninjaException.cpp
                  ninja_init.cpp
                  ninjaMathUtility.cpp
                  ninjaUnits.cpp
                  ninja_threaded_exception.cpp
                  omp_guard.cpp
                  OutputWriter.cpp
                  pointInitialization.cpp
                  preconditioner.cpp
                  readInputFile.cpp
                  relief_fetch.cpp
                  Shade.cpp
                  ShapeVector.cpp
                  Slope.cpp
                  solar.cpp
                  solpos.cpp
                  srtmclient.cpp
                  stability.cpp
                  startRuns.cpp
                  stl_create.cpp
                  Style.cpp
                  surface_fetch.cpp
                  surfaceVectorField.cpp
                  SurfProperties.cpp
                  volVTK.cpp
                  WindNinjaInputs.cpp
                  windProfile.cpp
                  wn_3dArray.cpp
                  wn_3dScalarField.cpp
                  wn_3dVectorField.cpp
                  wn_Arrow.cpp
                  wxModelInitialization.cpp
                  wxModelInitializationFactory.cpp
                  wxStation.cpp
                  windninja.cpp
                  gcp_wx_init.cpp
                  ninjaTools.h
                  ninjaTools.cpp
                  windninja.h
                  ninjaArmy.h
                  OutputWriter.h
                  WindNinjaInputs.h
                  ninja.h
                  KmlVector.h
                  wxModelInitialization.h
                  init_tz.cpp
                  huvw_output.cpp)

if(NINJAFOAM)
    set(NINJA_SOURCES ${NINJA_SOURCES}
                    ninjafoam.cpp
                    foamDomainAverageInitialization.cpp
                    foamWxModelInitialization.cpp
                    foamGriddedInitialization.cpp)
endif(NINJAFOAM)

if(WITH_NOMADS_SUPPORT)
    set(NINJA_SOURCES ${NINJA_SOURCES}
                      nomads_wx_init.cpp
                      nomads.c
                      nomads_utc.c)
    if(NOT HAVE_TIMEGM)
        message("Using internal timegm")
        set(NINJA_SOURCES ${NINJA_SOURCES} timegm.c)
    endif(NOT HAVE_TIMEGM)
endif(WITH_NOMADS_SUPPORT)

set(LINK_LIBS ${NETCDF_LIBRARIES_C} 
              ${GDAL_LIBRARY} 
              ${CURL_LIBRARIES}
              ${Boost_LIBRARIES}
              ${SHAPELIB_LIBRARY})

if(NINJAFOAM)
    if(NOT WIN32)
        set(LINK_LIBS ${LINK_LIBS}
                      ${HWLOC_LIBRARY})
    endif()
endif(NINJAFOAM)


include_directories(${NINJA_INCLUDES})

if(WIN32)
    add_library(ninja STATIC ${NINJA_SOURCES})
    add_library(WindNinjadll SHARED ${NINJA_SOURCES})
    target_link_libraries(WindNinjadll PRIVATE ${LINK_LIBS})
    target_compile_definitions(WindNinjadll
        PUBLIC 
            WIN32_LEAN_AND_MEAN
            NOMINMAX
    )
    target_link_libraries(WindNinjadll PRIVATE ${LINK_LIBS} $<$<BOOL:${OPENMP_FOUND}>:OpenMP::OpenMP_CXX>)
else()
    if(APPLE)
        add_library(ninja STATIC ${NINJA_SOURCES})
    else()  # Linux
        add_library(ninja SHARED ${NINJA_SOURCES})
    endif()
endif()

target_link_libraries(ninja ${LINK_LIBS} $<$<BOOL:${OPENMP_FOUND}>:OpenMP::OpenMP_CXX>)


if(MSVC)
    target_compile_definitions(ninja
        PUBLIC 
            WIN32_LEAN_AND_MEAN
            NOMINMAX 
    )
endif()

option(WINDNINJA_EXPERIMENTAL_STENCIL "Build the opt-in structured CPU solver prototype" OFF)
if(WINDNINJA_EXPERIMENTAL_STENCIL)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR NOT CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR NOT OpenMP_CXX_FOUND)
        message(FATAL_ERROR "The experimental stencil solver requires Linux, GCC and OpenMP")
    endif()
    target_sources(ninja PRIVATE stencil_candidate.cpp)
    target_compile_definitions(ninja PRIVATE WINDNINJA_EXPERIMENTAL_STENCIL)
    set_property(SOURCE stencil_candidate.cpp APPEND PROPERTY COMPILE_OPTIONS -march=native)
endif()

target_include_directories(ninja PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}> $<INSTALL_INTERFACE:include>)


install(TARGETS ninja DESTINATION lib COMPONENT libs)
if(WIN32)
    install(TARGETS WindNinjadll DESTINATION ${lib_dest})
endif(WIN32)
if(MSVC)
    install(FILES $<TARGET_PDB_FILE:WindNinjadll>
        DESTINATION bin
        CONFIGURATIONS Debug RelWithDebInfo
        OPTIONAL
    )
endif()
install(FILES WindNinjaInputs.h ninja.h gdal_util.h callbackFunctions.h windninja.h ninja_errors.h DESTINATION include COMPONENT includes)

