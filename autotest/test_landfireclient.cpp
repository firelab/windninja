/******************************************************************************
 *
 * $Id$ 
 *
 * Project:  WindNinja
 * Purpose:  Test reading the input point comparison
 * Author:   Levi Malott <lmnn3@mst.edu>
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
#ifdef WITH_LCP_CLIENT

#include <string>
#include "gdal_priv.h"

#include "landfireclient.h"
#include "landfire_priority.h"

#include <boost/test/unit_test.hpp>

/******************************************************************************
*                        BEGIN "landfireclient" BOOST TEST SUITE
*******************************************************************************
*   Tests:
*       landfireclient/mackay
*       landfireclient/alaska
*       landfireclient/hawaii
*       landfireclient/unzip
******************************************************************************/
struct LandfireTestData
{
    LandfireTestData()
    {
        GDALAllRegister();
        OGRRegisterAll();
        osLcpFile = CPLString(CPLGenerateTempFilename("LANDFIRE_TEST")) + ".tif";
        CPLSetConfigOption("LCP_DOWNLOAD_WAIT", "10");
    }

    ~LandfireTestData()
    {
        VSIUnlink(osLcpFile.c_str());
    }

    void checkDownload()
    {
        BOOST_REQUIRE_EQUAL(lfcFetcher.FetchBoundingBox(adfBbox, 0.0, osLcpFile.c_str(), nullptr), 0);
        const char *drivers[] = {"GTiff", nullptr};
        const char *options[] = {"GEOREF_SOURCES=INTERNAL", nullptr};
        GDALDatasetUniquePtr raster(static_cast<GDALDataset *>(
            GDALOpenEx(osLcpFile.c_str(), GDAL_OF_RASTER, drivers, options, nullptr)));
        BOOST_REQUIRE(raster);
        BOOST_CHECK(!EQUAL(raster->GetProjectionRef(), ""));
    }

    double adfBbox[4];
    CPLString osLcpFile;
    LandfireClient lfcFetcher;
};

BOOST_FIXTURE_TEST_SUITE( landfireclient, LandfireTestData )

BOOST_AUTO_TEST_CASE( priority_query )
{
    BOOST_CHECK(landfirePriorityQuery(nullptr, "").empty());
    BOOST_CHECK(landfirePriorityQuery("", "default").empty());
    BOOST_CHECK_EQUAL(landfirePriorityQuery(nullptr, "default"), "&Priority_Code=default");
    BOOST_CHECK_EQUAL(landfirePriorityQuery("a+b &c", "default"), "&Priority_Code=a%2Bb%20%26c");
}

BOOST_AUTO_TEST_CASE(invalid_status)
{
    struct Job
    {
        const char *submission;
        const char *statusResponse;
        int requests = 0;
    };
    auto respond = [](const char *url, CSLConstList, GDALProgressFunc, void *,
                      CPLHTTPFetchWriteFunc, void *, void *data) -> CPLHTTPResult *
    {
        auto &job = *static_cast<Job *>(data);
        ++job.requests;
        const char *body = strstr(url, "/submit?") ? job.submission : job.statusResponse;
        auto *result = static_cast<CPLHTTPResult *>(CPLCalloc(1, sizeof(CPLHTTPResult)));
        result->pabyData = reinterpret_cast<GByte *>(CPLStrdup(body));
        result->nDataLen = static_cast<int>(strlen(body));
        return result;
    };

    CPLConfigOptionSetter wait("LCP_DOWNLOAD_WAIT", "0", false);
    CPLConfigOptionSetter attempts("LCP_MAX_DOWNLOAD_TRIES", "2", false);
    CPLStringList options;
    options.SetNameValue("PRODUCT", "LF2020_Elev");
    double bounds[] = {44.0, -113.5, 43.9, -113.6};
    auto checkFailure = [&](const char *submission, const char *status, int expectedRequests)
    {
        Job job{submission, status};
        BOOST_REQUIRE(CPLHTTPPushFetchCallback(respond, &job));
        const auto result = lfcFetcher.FetchBoundingBox(bounds, 0, osLcpFile.c_str(), options.List());
        CPLHTTPPopFetchCallback();
        BOOST_CHECK_EQUAL(job.requests, expectedRequests);
        BOOST_CHECK_EQUAL(result, SURF_FETCH_E_TIMEOUT);
    };

    const char *pending = R"({"status":"Pending","jobId":"test"})";
    for(const char *body : {R"({"message":"JobId not found.","success":false})",
                            R"({"status":"Succeeded","outputFile":null})", "", "invalid"})
        checkFailure(pending, body, 2);

    for(const char *rejected : {R"({"jobId":"test","status":"Pending","success":false})",
                                R"({"jobId":"test","status":"Pending","success":"false"})"})
    {
        checkFailure(rejected, pending, 1);
        checkFailure(pending, rejected, 2);
    }
    checkFailure(R"({"jobId":"test","success":"true"})", R"({"status":"Failed"})", 2);
}

BOOST_AUTO_TEST_CASE( mackay )
{
    /*
    ** This is a typical size for windninja, but the landfire client is slow.
    ** Increase the time out period so we can hope to get a real answer and a
    ** real-world test.
    */
    /* mackay */
    adfBbox[0] =   44.0249023401036;
    adfBbox[1] = -113.463446144564;
    adfBbox[2] =   43.7832152227745;
    adfBbox[3] = -113.749693430469;

    checkDownload();
}

BOOST_AUTO_TEST_CASE( alaska )
{
    /* alaska */
    adfBbox[0] =  63.797157;
    adfBbox[1] = -146.738977;
    adfBbox[2] = 63.78351;
    adfBbox[3] = -146.769276;

    checkDownload();
}

BOOST_AUTO_TEST_CASE( alaska_bad_geom )
{
    /* alaska */
    adfBbox[0] =  67.272;
    adfBbox[1] = -149.851;
    adfBbox[2] = 67.17;
    adfBbox[3] = -149.99;

    checkDownload();
}

BOOST_AUTO_TEST_CASE( alaska_out )
{
    /* alaska */
    adfBbox[0] =  56.7644;
    adfBbox[1] = -157.5026;
    adfBbox[2] = 56.6964;
    adfBbox[3] = -157.5511;

    CPLPushErrorHandler( CPLQuietErrorHandler );
    int rc = lfcFetcher.FetchBoundingBox( adfBbox, 0.0, osLcpFile.c_str() , NULL );
    CPLPopErrorHandler();
    BOOST_CHECK_EQUAL(rc, SURF_FETCH_E_BOUNDS_ERR);
}

BOOST_AUTO_TEST_CASE( hawaii )
{
    /* hawaii */
    adfBbox[0] =  19.7356;
    adfBbox[1] = -155.385;
    adfBbox[2] =  19.7345;
    adfBbox[3] = -155.400;

    checkDownload();
}

BOOST_AUTO_TEST_CASE( unzip )
{
    BOOST_CHECK( lfcFetcher.SelfTest() == 0 );
}

BOOST_AUTO_TEST_SUITE_END()

#endif /* WITH_LCP_CLIENT */
/******************************************************************************
*                        END "landfireclient" BOOST TEST SUITE
*****************************************************************************/
