/******************************************************************************
 *
 * $Id$
 *
 * Project:  WindNinja
 * Purpose:  Class that stores all inputs to run WindNinja
 * Author:   Jason Forthofer <jforthofer@gmail.com>
 *
 ******************************************************************************
 *
 * THIS SOFTWARE WAS DEVELOPED AT THE ROCKY MOUNTAIN RESEARCH STATION (RMRS)
 * MISSOULA FIRE SCIENCES LABORATORY BY EMPLOYEES OF THE FEDERAL GOVERNMENT
 * IN THE COURSE OF THEIR OFFICIAL DUTIES. PURSUANT TO TITLE 17 SECTION 105
 * OF THE UNITED STATES CODE, THIS SOFTWARE IS NOT SUBJECT TO COPYRIGHT
 * PROTECTION AND IS IN THE PUBLIC DOMAIN. RMRS MISSOULA FIRE SCIENCES
 * LABORATORY ASSUMES NO RESPONSIBILITY WHATSOEVER FOR ITS USE BY OTHER
 * PARTIES,  AND MAKES NO GUARANTEES, EXPRESSED OR IMPLIED, ABOUT ITS QUALITY,
 * RELIABILITY, OR ANY OTHER CHARACTERISTIC.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
 * OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL
 * THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
 * DEALINGS IN THE SOFTWARE.
 *
 *****************************************************************************/

#include "WindNinjaInputs.h"

WindNinjaInputs::WindNinjaInputs()
: ninjaTime(boost::local_time::not_a_date_time)
{
    //Initialize variables
    Com = new ninjaComClass();
    inputsRunNumber = -9999;
    vegetation = WindNinjaInputs::trees;
    initializationMethod = WindNinjaInputs::noInitializationFlag;
    inputSpeedUnits = velocityUnits::milesPerHour;
    outputSpeedUnits = velocityUnits::milesPerHour;
    inputSpeed = -1.0;
    inputDirection_geog = -1.0;
    inputDirection_proj = -1.0;
    inputWindHeightUnits = lengthUnits::meters;
    inputWindHeight = -1.0;
    outputWindHeightUnits = lengthUnits::meters;
    outputWindHeight = -1.0;
    stationFetch=false;
    matchWxStations = false;
    outer_relax = atof(CPLGetConfigOption("NINJA_POINT_MATCH_OUT_RELAX", "1.0"));
    CPLDebug("NINJA", "Setting NINJA_POINT_MATCH_OUT_RELAX to %lf", outer_relax);
    //outer_relax = 0.01;
    diurnalWinds = false;
    airTempUnits = temperatureUnits::F;
    airTemp = -10000;
    cloudCoverUnits = coverUnits::percent;
    cloudCover = -1.0;
    latitude = -10000.0;
    longitude = -10000.0;
    numberCPUs = 1;
    outputBufferClipping = 0.0;
    googOutFlag = false;

    googColor = "default";
    googVectorScale = false;
    googUseConsistentColorScale = false;

    googSpeedScaling = KmlVector::equal_interval;
    googLineWidth = 1.0;
    wxModelGoogOutFlag = false;
    wxModelGoogSpeedScaling = KmlVector::equal_interval;
    wxModelGoogLineWidth = 3.0;
    shpOutFlag = false;
    
    asciiOutFlag = false;
    asciiAaigridOutFlag = false;
    asciiJsonOutFlag = false;
    asciiProjOutFlag = false;
    asciiGeogOutFlag = false;
    asciiUvOutFlag = false;

    geoTiffOutFlag = false;
    geoTiffFile = "!set";
    geoTiffResolution = -1.0;
    geoTiffUnits = lengthUnits::meters;

    huvw0OutFlag =false;
    huvwOutFlag = false;

    wxModelShpOutFlag = false;
    wxModelAsciiOutFlag = false;
    wxModelGeoTiffOutFlag = false;
    wxModelGeoTiffFile = "!set";
    txtOutFlag = false;
    volVTKOutFlag = false;
    kmlFile = "!set";
    kmzFile = "!set";
    wxModelKmlFile = "!set";
    wxModelKmzFile = "!set";
    kmzResolution = -1.0;
    kmzUnits = lengthUnits::meters;
    shpFile = "!set";
    dbfFile = "!set";
    wxModelShpFile = "!set";
    wxModelDbfFile = "!set";
    shpResolution = -1.0;
    shpUnits = lengthUnits::meters;
    velFile = "!set";
    wxModelVelFile = "!set";
    velResolution = -1.0;
    velOutputFileDistanceUnits = lengthUnits::meters;
    angFile = "!set";
    atmOutFlag = false;
    wxModelAngFile = "!set";
    angResolution = -1.0;
    angOutputFileDistanceUnits = lengthUnits::meters;
    legFile = "!set";
    dateTimeLegFile = "!set";
    volVTKFile = "!set";
    pdfOutFlag = false;
    pdfDEMFileName = "!set";
    pdfResolution = -1.0;
    pdfLineWidth  = 1.0;
    pdfUnits = lengthUnits::meters;
    pdfFile = "!set";
    pdfBaseType = TOPOFIRE;
    pdfWidth = 8.5;
    pdfHeight = 11.0;
    pdfDPI = 150;
    fgbzOutFlag = false;
    fgbzFile = "!set";
    fgbzResolution = -1.0;
    fgbzUnits = lengthUnits::meters;
    fgbzColor = "default";
    fgbzVectorScale = false;
    fgbzUseConsistentColorScale = false;
    fgbzSpeedScaling = OutputWriter::equal_interval;
    fgbzLineWidth = 1.0;
    wxModelFgbzOutFlag = false;
    wxModelFgbzFile = "!set";
    wxModelFgbzSpeedScaling = OutputWriter::equal_interval;
    wxModelFgbzLineWidth = 3.0;
    keepOutGridsInMemory = false;
    customOutputPath = "!set";
#ifdef NINJA_SPEED_TESTING
    speedDampeningRatio = 1;
#endif
    downDragCoeff = 0.0001;
    downEntrainmentCoeff = 0.01;
    upDragCoeff = 0.2;
    upEntrainmentCoeff = 0.2;
    stabilityFlag = false;
    alphaStability = -1;
#ifdef FRICTION_VELOCITY
    frictionVelocityFlag = false; 
    frictionVelocityCalculationMethod = "!set";
    ustarFile = "!set";
#endif
#ifdef EMISSIONS
    dustFilename = "!set";
    dustFileOut = "!set";
    dustFlag = false;
    dustFile = "!set";
    ustarFile = "!set";
#endif
#ifdef NINJAFOAM
    nIterations = 1000;
    meshCount = -1;
    ninjafoamMeshChoice = WindNinjaInputs::fine;
    existingCaseDirectory = "!set";
    stlFile = "!set";
    speedInitGridFilename = "!set";
    dirInitGridFilename= "!set";
    foamVelocityGrid = -1.0;
    foamAngleGrid = -1.0;
    foamWxForecastIdentifier = "!set";
    writeTurbulence = false;
    colMax_colHeightAGL = 457.2;  // default value of 457.2 m is 1500 ft
    colMax_colHeightAGL_units = lengthUnits::meters;
#endif
    
    outputPointsFilename = "!set";
    inputPointsFilename = "!set";

    outputPath = "!set";

#ifdef _OPENMP
    omp_set_max_active_levels(1);
    omp_set_dynamic(false);
#endif //_OPENMP

}

WindNinjaInputs::~WindNinjaInputs()
{
    delete Com;
}

/**
 * Copy constructor.
 * @param rhs WindNinjaInputs object to be copied.
 */
WindNinjaInputs::WindNinjaInputs(const WindNinjaInputs &rhs)
: ninjaTime(boost::local_time::not_a_date_time)
{
    Com = new ninjaComClass(*rhs.Com);

    inputsRunNumber = rhs.inputsRunNumber;

    vegetation = rhs.vegetation;

    speedInitGridFilename = rhs.speedInitGridFilename;
    dirInitGridFilename = rhs.dirInitGridFilename;
    initializationMethod = rhs.initializationMethod;
    forecastFilename = rhs.forecastFilename;
    inputSpeedUnits = rhs.inputSpeedUnits;
    outputSpeedUnits = rhs.outputSpeedUnits;
    inputSpeed = rhs.inputSpeed;
    inputDirection_geog = rhs.inputDirection_geog;
    inputDirection_proj = rhs.inputDirection_proj;
    inputWindHeightUnits = rhs.inputWindHeightUnits;
    inputWindHeight = rhs.inputWindHeight;
    outputWindHeightUnits = rhs.outputWindHeightUnits;
    outputWindHeight = rhs.outputWindHeight;

    stations = rhs.stations;
    realStations = rhs.realStations;
    wxStationFilename = rhs.wxStationFilename;
    stationsScratch = rhs.stationsScratch;
    stationsOldInput = rhs.stationsOldInput;
    stationsOldOutput = rhs.stationsOldOutput;
    stationFetch=rhs.stationFetch;
    matchWxStations = rhs.matchWxStations;
    outer_relax = rhs.outer_relax;
    CPLDebug("NINJA", "Setting NINJA_POINT_MATCH_OUT_RELAX to %lf", outer_relax);
    diurnalWinds = rhs.diurnalWinds;
#ifdef EMISSIONS
    dustFlag = rhs.dustFlag;
    dustFilename = rhs.dustFilename;
    dustFileOut = rhs.dustFileOut;
    dustFile = rhs.dustFile;
    ustarFile = rhs.ustarFile;
#endif
#ifdef NINJAFOAM
    nIterations = rhs.nIterations;
    meshCount = rhs.meshCount;
    ninjafoamMeshChoice = rhs.ninjafoamMeshChoice;
    existingCaseDirectory = rhs.existingCaseDirectory;
    stlFile = rhs.stlFile;
    foamVelocityGrid = rhs.foamVelocityGrid;
    foamAngleGrid = rhs.foamAngleGrid;
    foamWxTimeList = rhs.foamWxTimeList;
    foamWxForecastIdentifier = rhs.foamWxForecastIdentifier;
    writeTurbulence = rhs.writeTurbulence;
    colMax_colHeightAGL = rhs.colMax_colHeightAGL;
    colMax_colHeightAGL_units = rhs.colMax_colHeightAGL_units;
#endif
    outputPointsFilename = rhs.outputPointsFilename;
    inputPointsFilename = rhs.inputPointsFilename;
    pointsNamesList = rhs.pointsNamesList;
    latList = rhs.latList;
    lonList = rhs.lonList;
    heightList = rhs.heightList;
    projYList = rhs.projYList;
    projXList = rhs.projXList;

    ninjaTime = rhs.ninjaTime;
    if(rhs.ninjaTimeZone.get() == NULL)   //If pointer is NULL
        ninjaTimeZone.reset();
    else if(rhs.ninjaTimeZone->to_posix_string().empty()) //If pointer is good, but posix string is empty
        ninjaTimeZone.reset();
    else  //Else it is a good time zone pointer, so set accordingly
        ninjaTimeZone = boost::local_time::time_zone_ptr (new boost::local_time::posix_time_zone(rhs.ninjaTimeZone->to_posix_string()));

    airTempUnits = rhs.airTempUnits;
    airTemp = rhs.airTemp;
    cloudCoverUnits = rhs.cloudCoverUnits;
    cloudCover = rhs.cloudCover;
    latitude = rhs.latitude;
    longitude = rhs.longitude;
    numberCPUs = rhs.numberCPUs;
    outputBufferClipping = rhs.outputBufferClipping;
    googOutFlag = rhs.googOutFlag;
    googSpeedScaling = rhs.googSpeedScaling;
    googLineWidth = rhs.googLineWidth;
    googColor = rhs.googColor;
    googVectorScale = rhs.googVectorScale;
    googUseConsistentColorScale = rhs.googUseConsistentColorScale;
    wxModelGoogOutFlag = rhs.wxModelGoogOutFlag;
    wxModelGoogSpeedScaling = rhs.wxModelGoogSpeedScaling;
    wxModelGoogLineWidth = rhs.wxModelGoogLineWidth;
    shpOutFlag = rhs.shpOutFlag;

    asciiOutFlag = rhs.asciiOutFlag;
    asciiAaigridOutFlag = rhs.asciiAaigridOutFlag;
    asciiJsonOutFlag = rhs.asciiJsonOutFlag;
    asciiProjOutFlag = rhs.asciiProjOutFlag;
    asciiGeogOutFlag = rhs.asciiGeogOutFlag;
    asciiUvOutFlag = rhs.asciiUvOutFlag;

    geoTiffOutFlag = rhs.geoTiffOutFlag;
    geoTiffFile = rhs.geoTiffFile;
    geoTiffResolution = rhs.geoTiffResolution;
    geoTiffUnits = rhs.geoTiffUnits;

    huvwSuffix = rhs.huvwSuffix;
    huvwOutFlag = rhs.huvwOutFlag;
    huvwTifFile = rhs.huvwTifFile;
    huvw0OutFlag = rhs.huvw0OutFlag;
    huvw0TifFile = rhs.huvw0TifFile;

    wxModelShpOutFlag = rhs.wxModelShpOutFlag;
    wxModelAsciiOutFlag = rhs.wxModelAsciiOutFlag;
    wxModelGeoTiffOutFlag = rhs.wxModelGeoTiffOutFlag;
    wxModelGeoTiffFile = rhs.wxModelGeoTiffFile;
    txtOutFlag = rhs.txtOutFlag;
    volVTKOutFlag = rhs.volVTKOutFlag;
    kmlFile = rhs.kmlFile;
    kmzFile = rhs.kmzFile;
    wxModelKmlFile = rhs.wxModelKmlFile;
    wxModelKmzFile = rhs.wxModelKmzFile;
    kmzResolution = rhs.kmzResolution;
    kmzUnits = rhs.kmzUnits;
    shpFile = rhs.shpFile;
    dbfFile = rhs.dbfFile;
    wxModelShpFile = rhs.wxModelShpFile;
    wxModelDbfFile = rhs.wxModelDbfFile;
    shpResolution = rhs.shpResolution;
    shpUnits = rhs.shpUnits;
    pdfOutFlag = rhs.pdfOutFlag;
    pdfDEMFileName = rhs.pdfDEMFileName;
    pdfResolution = rhs.pdfResolution;
    pdfLineWidth  = rhs.pdfLineWidth;
    pdfUnits = rhs.pdfUnits;
    pdfFile = rhs.pdfFile;
    pdfBaseType = rhs.pdfBaseType;
    pdfWidth = rhs.pdfWidth;
    pdfHeight = rhs.pdfHeight;
    pdfDPI = rhs.pdfDPI;
    velFile = rhs.velFile;
    wxModelVelFile = rhs.wxModelVelFile;
    velResolution = rhs.velResolution;
    velOutputFileDistanceUnits = rhs.velOutputFileDistanceUnits;
    angFile = rhs.angFile;
    atmOutFlag = rhs.atmOutFlag;
    wxModelAngFile = rhs.wxModelAngFile;
    angResolution = rhs.angResolution;
    angOutputFileDistanceUnits = rhs.angOutputFileDistanceUnits;
    legFile = rhs.legFile;
    dateTimeLegFile = rhs.dateTimeLegFile;
    wxModelLegFile = rhs.wxModelLegFile;
    dateTimewxModelLegFile = rhs.dateTimewxModelLegFile;
    volVTKFile = rhs.volVTKFile;
    keepOutGridsInMemory = rhs.keepOutGridsInMemory;
    fgbzOutFlag = rhs.fgbzOutFlag;
    fgbzFile = rhs.fgbzFile;
    fgbzResolution = rhs.fgbzResolution;
    fgbzUnits = rhs.fgbzUnits;
    fgbzSpeedScaling = rhs.fgbzSpeedScaling;
    fgbzColor = rhs.fgbzColor;
    fgbzVectorScale = rhs.fgbzVectorScale;
    fgbzLineWidth = rhs.fgbzLineWidth;
    fgbzUseConsistentColorScale = rhs.fgbzUseConsistentColorScale;
    wxModelFgbzOutFlag = rhs.wxModelFgbzOutFlag;
    wxModelFgbzFile = rhs.wxModelFgbzFile;
    wxModelFgbzSpeedScaling = rhs.wxModelFgbzSpeedScaling;
    wxModelFgbzLineWidth = rhs.wxModelFgbzLineWidth;
    customOutputPath = rhs.customOutputPath;

#ifdef NINJA_SPEED_TESTING
    speedDampeningRatio = rhs.speedDampeningRatio;
#endif

    downDragCoeff = rhs.downDragCoeff;
    downEntrainmentCoeff = rhs.downEntrainmentCoeff;
    upDragCoeff = rhs.upDragCoeff;
    upEntrainmentCoeff = rhs.upEntrainmentCoeff;

    stabilityFlag = rhs.stabilityFlag;
    alphaStability = rhs.alphaStability;
#ifdef FRICTION_VELOCITY
    frictionVelocityFlag = rhs.frictionVelocityFlag;
    frictionVelocityCalculationMethod = rhs.frictionVelocityCalculationMethod;
    ustarFile = rhs.ustarFile;
#endif

    outputPath = rhs.outputPath;

    //class crap
    dem = rhs.dem;
    surface = rhs.surface;

#ifdef _OPENMP
    omp_set_max_active_levels(1);
    omp_set_dynamic(false);
#endif //_OPENMP

}

/**
 * Comparison operator.
 * For use in detecting duplicate runs. Only a subset
 * of inputs (those necessary to ID duplicate runs from
 * the GUI) are checked.
 * @param rhs WindNinjaInputs object to compare with.
 * @return true if objects are equal, otherwise false.
 */
bool WindNinjaInputs::operator==(const WindNinjaInputs &rhs) const
{
    if( inputSpeed == rhs.inputSpeed &&
        inputSpeedUnits == rhs.inputSpeedUnits &&
        inputDirection_geog == rhs.inputDirection_geog &&
        inputDirection_proj == rhs.inputDirection_proj &&
        airTemp == rhs.airTemp &&
        airTempUnits == rhs.airTempUnits &&
        cloudCover == rhs.cloudCover &&
        cloudCoverUnits == rhs.cloudCoverUnits &&
        ninjaTime == rhs.ninjaTime &&
        diurnalWinds == rhs.diurnalWinds)
    {
        return true;
    }
    else{
        return false;
    }
}

/**
 * Equals operator.
 * @param rhs WindNinjaInputs object to set equal to.
 * @return A referece to a copied rhs.
 */
WindNinjaInputs &WindNinjaInputs::operator=(const WindNinjaInputs &rhs)
{
  if(&rhs != this)
    {
      delete Com;
      Com = new ninjaComClass();
      *Com = *rhs.Com;

      inputsRunNumber = rhs.inputsRunNumber;

      vegetation = rhs.vegetation;

      speedInitGridFilename = rhs.speedInitGridFilename;
      dirInitGridFilename = rhs.dirInitGridFilename;
      initializationMethod = rhs.initializationMethod;
      forecastFilename = rhs.forecastFilename;
      inputSpeedUnits = rhs.inputSpeedUnits;
      outputSpeedUnits = rhs.outputSpeedUnits;
      inputSpeed = rhs.inputSpeed;
      inputDirection_geog = rhs.inputDirection_geog;
      inputDirection_proj = rhs.inputDirection_proj;
      inputWindHeightUnits = rhs.inputWindHeightUnits;
      inputWindHeight = rhs.inputWindHeight;
      outputWindHeightUnits = rhs.outputWindHeightUnits;
      outputWindHeight = rhs.outputWindHeight;

      stations = rhs.stations;
      realStations = rhs.realStations;
      wxStationFilename = rhs.wxStationFilename;
      stationsScratch = rhs.stationsScratch;
      stationsOldInput = rhs.stationsOldInput;
      stationsOldOutput = rhs.stationsOldOutput;
      stationFetch=rhs.stationFetch;
      matchWxStations = rhs.matchWxStations;
      outer_relax = rhs.outer_relax;
      CPLDebug("NINJA", "Setting NINJA_POINT_MATCH_OUT_RELAX to %lf", outer_relax);
      diurnalWinds = rhs.diurnalWinds;
#ifdef EMISSIONS
      dustFlag = rhs.dustFlag;
      dustFilename = rhs.dustFilename;
      dustFileOut = rhs.dustFileOut;
      dustFile = rhs.dustFile;
      ustarFile = rhs.ustarFile;
#endif
#ifdef NINJAFOAM
      nIterations = rhs.nIterations;
      meshCount = rhs.meshCount;
      ninjafoamMeshChoice = rhs.ninjafoamMeshChoice;
      existingCaseDirectory = rhs.existingCaseDirectory;
      stlFile = rhs.stlFile;
      foamVelocityGrid = rhs.foamVelocityGrid;
      foamAngleGrid = rhs.foamAngleGrid;
      foamWxTimeList = rhs.foamWxTimeList;
      foamWxForecastIdentifier = rhs.foamWxForecastIdentifier;
      writeTurbulence = rhs.writeTurbulence;
      colMax_colHeightAGL = rhs.colMax_colHeightAGL;
      colMax_colHeightAGL_units = rhs.colMax_colHeightAGL_units;
#endif
      outputPointsFilename = rhs.outputPointsFilename;
      inputPointsFilename = rhs.inputPointsFilename;
      pointsNamesList = rhs.pointsNamesList;
      latList = rhs.latList;
      lonList = rhs.lonList;
      heightList = rhs.heightList;
      projYList = rhs.projYList;
      projXList = rhs.projXList;

      ninjaTime = rhs.ninjaTime;
      if(rhs.ninjaTimeZone.get() == NULL)   //If pointer is NULL
          ninjaTimeZone.reset();
      else if(rhs.ninjaTimeZone->to_posix_string().empty()) //If pointer is good, but posix string is empty
          ninjaTimeZone.reset();
      else  //Else it is a good time zone pointer, so set accordingly
          ninjaTimeZone = boost::local_time::time_zone_ptr (new boost::local_time::posix_time_zone(rhs.ninjaTimeZone->to_posix_string()));

      airTempUnits = rhs.airTempUnits;
      airTemp = rhs.airTemp;
      cloudCoverUnits = rhs.cloudCoverUnits;
      cloudCover = rhs.cloudCover;
      latitude = rhs.latitude;
      longitude = rhs.longitude;
      numberCPUs = rhs.numberCPUs;
      outputBufferClipping = rhs.outputBufferClipping;
      googOutFlag = rhs.googOutFlag;
      googSpeedScaling = rhs.googSpeedScaling;
      googLineWidth = rhs.googLineWidth;
      googColor = rhs.googColor;
      googVectorScale = rhs.googVectorScale;
      googUseConsistentColorScale = rhs.googUseConsistentColorScale;
      wxModelGoogOutFlag = rhs.wxModelGoogOutFlag;
      wxModelGoogSpeedScaling = rhs.wxModelGoogSpeedScaling;
      wxModelGoogLineWidth = rhs.wxModelGoogLineWidth;
      shpOutFlag = rhs.shpOutFlag;

      asciiOutFlag = rhs.asciiOutFlag;
      asciiAaigridOutFlag = rhs.asciiAaigridOutFlag;
      asciiJsonOutFlag = rhs.asciiJsonOutFlag;
      asciiProjOutFlag = rhs.asciiProjOutFlag;
      asciiGeogOutFlag = rhs.asciiGeogOutFlag;
      asciiUvOutFlag = rhs.asciiUvOutFlag;

      geoTiffOutFlag = rhs.geoTiffOutFlag;
      geoTiffFile = rhs.geoTiffFile;
      geoTiffResolution = rhs.geoTiffResolution;
      geoTiffUnits = rhs.geoTiffUnits;

      huvwSuffix = rhs.huvwSuffix;
      huvwOutFlag = rhs.huvwOutFlag;
      huvwTifFile = rhs.huvwTifFile;
      huvw0OutFlag = rhs.huvw0OutFlag;
      huvw0TifFile = rhs.huvw0TifFile;

      wxModelShpOutFlag = rhs.wxModelShpOutFlag;
      wxModelAsciiOutFlag = rhs.wxModelAsciiOutFlag;
      wxModelGeoTiffOutFlag = rhs.wxModelGeoTiffOutFlag;
      wxModelGeoTiffFile = rhs.wxModelGeoTiffFile;
      txtOutFlag = rhs.txtOutFlag;
      volVTKOutFlag = rhs.volVTKOutFlag;
      kmlFile = rhs.kmlFile;
      kmzFile = rhs.kmzFile;
      wxModelKmlFile = rhs.wxModelKmlFile;
      wxModelKmzFile = rhs.wxModelKmzFile;
      kmzResolution = rhs.kmzResolution;
      kmzUnits = rhs.kmzUnits;
      shpFile = rhs.shpFile;
      dbfFile = rhs.dbfFile;
      wxModelShpFile = rhs.wxModelShpFile;
      wxModelDbfFile = rhs.wxModelDbfFile;
      shpResolution = rhs.shpResolution;
      shpUnits = rhs.shpUnits;
      pdfOutFlag = rhs.pdfOutFlag;
      pdfDEMFileName = rhs.pdfDEMFileName;
      pdfResolution = rhs.pdfResolution;
      pdfLineWidth  = rhs.pdfLineWidth ;
      pdfUnits = rhs.pdfUnits;
      pdfFile = rhs.pdfFile;
      pdfBaseType = rhs.pdfBaseType;
      pdfWidth = rhs.pdfWidth;
      pdfHeight = rhs.pdfHeight;
      pdfDPI = rhs.pdfDPI;
      velFile = rhs.velFile;
      wxModelVelFile = rhs.wxModelVelFile;
      velResolution = rhs.velResolution;
      velOutputFileDistanceUnits = rhs.velOutputFileDistanceUnits;
      angFile = rhs.angFile;
      atmOutFlag = rhs.atmOutFlag;
      wxModelAngFile = rhs.wxModelAngFile;
      angResolution = rhs.angResolution;
      angOutputFileDistanceUnits = rhs.angOutputFileDistanceUnits;
      legFile = rhs.legFile;
      dateTimeLegFile = rhs.dateTimeLegFile;
      wxModelLegFile = rhs.wxModelLegFile;
      dateTimewxModelLegFile = rhs.dateTimewxModelLegFile;
      volVTKFile = rhs.volVTKFile;
      keepOutGridsInMemory = rhs.keepOutGridsInMemory;
      fgbzOutFlag = rhs.fgbzOutFlag;
      fgbzFile = rhs.fgbzFile;
      fgbzResolution = rhs.fgbzResolution;
      fgbzUnits = rhs.fgbzUnits;
      fgbzSpeedScaling = rhs.fgbzSpeedScaling;
      fgbzColor = rhs.fgbzColor;
      fgbzVectorScale = rhs.fgbzVectorScale;
      fgbzLineWidth = rhs.fgbzLineWidth;
      fgbzUseConsistentColorScale = rhs.fgbzUseConsistentColorScale;
      wxModelFgbzOutFlag = rhs.wxModelFgbzOutFlag;
      wxModelFgbzFile = rhs.wxModelFgbzFile;
      wxModelFgbzSpeedScaling = rhs.wxModelFgbzSpeedScaling;
      wxModelFgbzLineWidth = rhs.wxModelFgbzLineWidth;
      customOutputPath = rhs.customOutputPath;

#ifdef NINJA_SPEED_TESTING
      speedDampeningRatio = rhs.speedDampeningRatio;
#endif

      downDragCoeff = rhs.downDragCoeff;
      downEntrainmentCoeff = rhs.downEntrainmentCoeff;
      upDragCoeff = rhs.upDragCoeff;
      upEntrainmentCoeff = rhs.upEntrainmentCoeff;

      stabilityFlag = rhs.stabilityFlag;
      alphaStability = rhs.alphaStability;
#ifdef FRICTION_VELOCITY
      frictionVelocityFlag = rhs.frictionVelocityFlag;
      frictionVelocityCalculationMethod = rhs.frictionVelocityCalculationMethod;
      ustarFile = rhs.ustarFile;
#endif

      outputPath = rhs.outputPath;

      //class crap
      dem = rhs.dem;
      surface = rhs.surface;

#ifdef _OPENMP
      omp_set_max_active_levels(1);
      omp_set_dynamic(false);
#endif //_OPENMP

    }
  return *this;
}


