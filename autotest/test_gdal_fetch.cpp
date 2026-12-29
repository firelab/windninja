/******************************************************************************
 *
 * $Id$
 *
 * Project:  WindNinja
 * Purpose:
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

#include "fetch_factory.h"
#include "gdal_priv.h"
#include "gdal_util.h"
#include "ninja_conv.h"

#include <boost/test/unit_test.hpp>
#include <memory>
#include <string>

struct GdalTestData
{
    GdalTestData()
    {
        GDALAllRegister();
    }

    ~GdalTestData()
    {
        VSIUnlink(filename.c_str());
    }

    void fetchMackay(double inset)
    {
        double bounds[] = {44.0249023401036 - inset, -113.463446144564 - inset,
                           43.7832152227745 + inset, -113.749693430469 + inset};
        std::unique_ptr<SurfaceFetch> fetch(FetchFactory::GetSurfaceFetch(
            FetchFactory::CUSTOM_GDAL, FindDataPath("mackay.tif")));
        BOOST_REQUIRE(fetch);
        int rc = fetch->FetchBoundingBox(bounds, 30.0, filename.c_str(), nullptr);
        BOOST_REQUIRE_GE(rc, 0);
        GDALDatasetUniquePtr dataset(static_cast<GDALDataset *>(GDALOpen(filename.c_str(), GA_Update)));
        BOOST_REQUIRE(dataset);
        if(rc > 0)
            GDALFillBandNoData(dataset.get(), 1, 100);
        BOOST_CHECK(!GDALHasNoData(dataset.get(), 1));
        BOOST_CHECK_GT(dataset->GetRasterXSize(), 0);
        BOOST_CHECK_GT(dataset->GetRasterYSize(), 0);
        BOOST_REQUIRE_EQUAL(dataset->GetGeoTransform(transform), CE_None);
    }

    std::string filename = std::string(CPLGenerateTempFilename("GDAL_TEST")) + ".tif";
    double transform[6];
};

BOOST_FIXTURE_TEST_SUITE(gdal_fetch, GdalTestData)

BOOST_AUTO_TEST_CASE(us_box)
{
    fetchMackay(0.05);
}

BOOST_AUTO_TEST_CASE(mackay)
{
    fetchMackay(0.0);
    BOOST_CHECK_EQUAL(static_cast<int>(transform[0] + 0.5), 279635);
    BOOST_CHECK_EQUAL(transform[1], 30.0);
    BOOST_CHECK_EQUAL(transform[2], 0.0);
    BOOST_CHECK_EQUAL(static_cast<int>(transform[3] + 0.5), 4878315);
    BOOST_CHECK_EQUAL(transform[4], 0.0);
    BOOST_CHECK_EQUAL(transform[5], -30.0);
}

BOOST_AUTO_TEST_SUITE_END()
