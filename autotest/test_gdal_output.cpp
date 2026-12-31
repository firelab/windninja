/******************************************************************************
 *
 * Project:  WindNinja
 * Purpose:  Test gdal output
 * Author:   Kyle Shannon <kyle at pobox dot com>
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

#if defined(NINJA_GDAL_OUTPUT) && !defined(WIN32)
#include "ninja_conv.h"
#include "gdal_output.h"
#include <boost/test/unit_test.hpp>
#include <ogrsf_frmts.h>

namespace
{
struct WindVectors
{
    AsciiGrid<double> speed{10, 10, 500000, 5000000, 10, -9999, 5.0};
    AsciiGrid<double> direction{10, 10, 500000, 5000000, 10, -9999, 270.0};

    const std::string directory = CPLGenerateTempFilename("wind_vectors");

    WindVectors()
    {
        GDALAllRegister();
        OGRSpatialReference utm;
        BOOST_REQUIRE_EQUAL(utm.importFromEPSG(32612), OGRERR_NONE);
        char *wkt = nullptr;
        BOOST_REQUIRE_EQUAL(utm.exportToWkt(&wkt), OGRERR_NONE);
        speed.set_prjString(wkt);
        direction.set_prjString(wkt);
        CPLFree(wkt);
        BOOST_REQUIRE_EQUAL(VSIMkdir(directory.c_str(), 0700), 0);
    }

    ~WindVectors()
    {
        VSIRmdirRecursive(directory.c_str());
    }

    void checkOutput(const char *driver, const char *filename, bool arrows = true)
    {
        const std::string output = directory + "/" + filename;
        const char *path = output.c_str();
        const int flags = NINJA_OUTPUT_VECTOR | (arrows ? NINJA_OUTPUT_ARROWS : 0);
        BOOST_REQUIRE_EQUAL(NinjaGDALVectorOutput(driver, path, flags, speed, direction, nullptr), 0);
        GDALDatasetUniquePtr dataset(static_cast<GDALDataset *>(
            GDALOpenEx(path, GDAL_OF_VECTOR, nullptr, nullptr, nullptr)));
        BOOST_REQUIRE(dataset);
        auto *layer = dataset->GetLayer(0);
        BOOST_REQUIRE(layer);
        BOOST_CHECK_EQUAL(layer->GetFeatureCount(), speed.get_nRows() * speed.get_nCols());
        if(EQUAL(driver, "LIBKML"))
        {
            OGREnvelope bounds;
            BOOST_REQUIRE_EQUAL(layer->GetExtent(&bounds), OGRERR_NONE);
            // The grid starts on the central meridian of UTM zone 12N.
            BOOST_CHECK(bounds.MinX > -111.01 && bounds.MaxX < -110.99);
            BOOST_CHECK(bounds.MinY > 45.15 && bounds.MaxY < 45.16);
        }
        if(EQUAL(CPLGetExtension(path), "kmz"))
        {
            VSIStatBufL info;
            BOOST_REQUIRE_EQUAL(VSIStatL(CPLSPrintf("/vsizip/%s/legend.png", path), &info), 0);
            BOOST_CHECK_GT(info.st_size, 0);
        }
    }
};
} // namespace

BOOST_FIXTURE_TEST_SUITE(gdal_output, WindVectors)

BOOST_AUTO_TEST_CASE(shapefile)
{
    checkOutput("ESRI Shapefile", "test.shp", false);
}

BOOST_AUTO_TEST_CASE(create_failure)
{
    const std::string path = directory + "/blocked";
    VSILFILE *file = VSIFOpenL(path.c_str(), "wb");
    BOOST_REQUIRE(file);
    BOOST_REQUIRE_EQUAL(VSIFCloseL(file), 0);
    CPLErrorHandlerPusher quiet(CPLQuietErrorHandler);
    BOOST_CHECK_NE(NinjaGDALVectorOutput("ESRI Shapefile", path.c_str(), NINJA_OUTPUT_VECTOR,
                                         speed, direction, nullptr),
                   0);
}

BOOST_AUTO_TEST_CASE(write_arrow)
{
    for(int i = 0; i < direction.get_nRows(); ++i)
        for(int j = 0; j < direction.get_nCols(); ++j)
            direction(i, j) = i * j;
    checkOutput("ESRI Shapefile", "arrow.shp");
}

BOOST_AUTO_TEST_CASE(arrow_west)
{
    checkOutput("ESRI Shapefile", "west.shp");
}

BOOST_AUTO_TEST_CASE(kml)
{
    checkOutput("LIBKML", "test.kml");
}

BOOST_AUTO_TEST_CASE(kmz)
{
    checkOutput("LIBKML", "test.kmz");
}

BOOST_AUTO_TEST_CASE(kmz_color)
{
    for(int i = 0; i < speed.get_nRows(); ++i)
        for(int j = 0; j < speed.get_nCols(); ++j)
            speed(i, j) = i * j;
    checkOutput("LIBKML", "kmz_colors.kmz");
}

BOOST_AUTO_TEST_SUITE_END()
#endif
