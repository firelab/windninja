/******************************************************************************
 *
 * $Id$
 *
 * Project:  WindNinja
 * Purpose:  Client to download landscape files
 * Author:   Kyle Shannon <kyle@pobox.com>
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
#include "landfireclient.h"
#include "cpl_json.h"
#include "sensitive_http.h"
#include "landfire_priority.h"

#define SIZE (1024)

static bool fetchJobResponse(const char *url, CPLJSONObject &response)
{
    CPLHTTPResult *result = fetchSensitiveUrl(url);
    if(!result)
        return false;

    CPLJSONDocument document;
    bool parsed = false;
    if(result->nStatus == 0 && !result->pszErrBuf && result->pabyData && result->nDataLen > 0)
    {
        // Parser diagnostics may include sensitive parts of the response.
        CPLErrorHandlerPusher quiet(CPLQuietErrorHandler);
        parsed = document.LoadMemory(result->pabyData, result->nDataLen);
    }
    CPLHTTPDestroyResult(result);
    if(!parsed)
        return false;

    response = document.GetRoot();
    if(response.GetType() != CPLJSONObject::Type::Object)
        return false;

    const auto success = response["success"];
    if(success.GetType() == CPLJSONObject::Type::Unknown)
        return true;
    if(success.GetType() == CPLJSONObject::Type::Boolean)
        return success.ToBool();
    // GDAL converts any nonempty JSON string, including "false", to true.
    return success.GetType() == CPLJSONObject::Type::String && EQUAL(success.ToString().c_str(), "true");
}

LandfireClient::LandfireClient() : SurfaceFetch()
{
    xRes = 30.0;
    yRes = 30.0;
    northeast_x = -62;
    northeast_y = 50;
    southeast_x = -62;
    southeast_y = 23;
    southwest_x = -160;
    southwest_y = 23;
    northwest_x = -160;
    northwest_y = 50;
}

LandfireClient::~LandfireClient()
{
}

SURF_FETCH_E LandfireClient::FetchBoundingBox( double *bbox, double resolution,
                                               const char *filename,
                                               char **options )
{
    (void)resolution;
    if( NULL == filename )
    {
        CPLError(CE_Failure, CPLE_AppDefined, "Invalid input, The input filename is NULL.");
        return SURF_FETCH_E_BAD_INPUT;
    }

    // We have an arbitrary limit on request size, 0.001 degrees, 111 meters (roughly 364 feet)
    if( fabs( bbox[0] - bbox[2] ) < 0.001 || fabs( bbox[1] - bbox[3] ) < 0.001 )
    {
        CPLError(CE_Failure, CPLE_AppDefined, "Bounding box too small, must be greater than 0.001 x 0.001 degrees.");
        return SURF_FETCH_E_BOUNDS_ERR;
    }

    /*-----------------------------------------------------------------------------
     *  Local Variable Declarations
     *-----------------------------------------------------------------------------*/
    int nMaxTries = atoi( CPLGetConfigOption( "LCP_MAX_DOWNLOAD_TRIES", "300" ) );
    double dfWait = atof( CPLGetConfigOption( "LCP_DOWNLOAD_WAIT", "3" ) );
    const char *pszProduct = CPLStrdup( CSLFetchNameValue( options, "PRODUCT" ) );
    /*
    ** Stupidly simple heuristics to try to get the 'correct' product.
    */
    if( pszProduct == NULL || EQUAL( pszProduct, "" ) )
    {
        if( EQUAL( pszProduct, "" ) )
            CPLFree( (void*)pszProduct );
        std::string osDataPath = FindDataPath( "landfire.zip" );
        osDataPath = "/vsizip/" + osDataPath;
        const char *pszGeom;
        pszGeom = CPLSPrintf( "POLYGON((%lf %lf,%lf %lf,%lf %lf,%lf %lf,%lf %lf))",
                               bbox[1], bbox[0], bbox[3], bbox[0],
                               bbox[3], bbox[2], bbox[1], bbox[2],
                               bbox[1], bbox[0] );
        CPLDebug("LCP_CLIENT", "Testing if %s contains %s", osDataPath.c_str(), pszGeom);
        //using same code for all geographic areas, but could update by region as updates
        //become available. See codes at https://lfps.usgs.gov/products
        if( NinjaOGRContain( pszGeom, osDataPath.c_str(), "conus" ) )
        {
          pszProduct = CPLStrdup( "LF2020_Elev;LF2020_SlpD;LF2020_Asp;LF2024_FBFM40;LF2024_CC;" \
                                 "LF2024_CH;LF2024_CBD;LF2024_CBH" ); //2024 data
        }
        else if( NinjaOGRContain( pszGeom, osDataPath.c_str(), "ak" ) )
        {
            pszProduct = CPLStrdup( "LF2020_Elev;LF2020_SlpD;LF2020_Asp;LF2024_FBFM40;LF2024_CC;" \
                                   "LF2024_CH;LF2024_CBD;LF2024_CBH" ); //2024 data
        }
        else if( NinjaOGRContain( pszGeom, osDataPath.c_str(), "hi" ) )
        {
            pszProduct = CPLStrdup( "LF2020_Elev;LF2020_SlpD;LF2020_Asp;LF2024_FBFM40;LF2024_CC;" \
                                   "LF2024_CH;LF2024_CBD;LF2024_CBH" ); //2024 data
        }
        else
        {
            CPLError(CE_Failure, CPLE_AppDefined, "Failed to locate product. Requested DEM is outside of the Landfire client bounds.");
            return SURF_FETCH_E_BOUNDS_ERR;
        }
    }
    CPLDebug("LCP_CLIENT", "Using product: %s", pszProduct);
    const char *pszUrl;

    const char *pszTemp = CSLFetchNameValue( options, "OVERRIDE_BEST_UTM" );
    int nEpsgCode = -1;
    if( pszTemp == NULL )
    {
        //get UTM zone as EPSG
        nEpsgCode = BoundingBoxUtm( bbox );
    }
    else
    {
        nEpsgCode = atoi( pszTemp );
    }
    /*
    ** Better check?
    */
    if( nEpsgCode < 1 )
    {
        CPLError(CE_Failure, CPLE_AppDefined, "Invalid EPSG code.");
        CPLFree( (void*)pszProduct );
        return SURF_FETCH_E_BOUNDS_ERR;
    }

    /*-----------------------------------------------------------------------------
     *  Request a Model via the lfps.usgs.gov REST client
     *-----------------------------------------------------------------------------*/

    const std::string priority = landfirePriorityQuery(CPLGetConfigOption("LF_PRIORITY_CODE", nullptr));
    pszUrl = CPLSPrintf(
        LF_REQUEST_TEMPLATE,
        nEpsgCode,
        pszProduct,
        bbox[3],
        bbox[2],
        bbox[1],
        bbox[0],
        priority.c_str()
        );

    CPLFree( (void*)pszProduct );
    CPLDebug("LCP_CLIENT", "Submitting LANDFIRE request (priority: %s)", priority.empty() ? "no" : "yes");
    CPLJSONObject submission;
    if(!fetchJobResponse(pszUrl, submission) ||
       submission["jobId"].GetType() != CPLJSONObject::Type::String ||
       submission.GetString("jobId").empty())
    {
        CPLError(CE_Failure, CPLE_AppDefined, "Invalid LANDFIRE job submission response.");
        return SURF_FETCH_E_TIMEOUT;
    }

    m_JobId = submission.GetString("jobId");
    const std::string statusUrl = CPLSPrintf(LF_GET_STATUS_TEMPLATE, m_JobId.c_str());
    downloadUrl.clear();
    for(int attempt = 0; attempt < nMaxTries; ++attempt)
    {
        CPLJSONObject response;
        if(!fetchJobResponse(statusUrl.c_str(), response) ||
           response["status"].GetType() != CPLJSONObject::Type::String ||
           response.GetString("status").empty())
        {
            CPLError(CE_Failure, CPLE_AppDefined, "Invalid LANDFIRE job status response.");
            return SURF_FETCH_E_TIMEOUT;
        }

        const std::string status = response.GetString("status");
        if(EQUAL(status.c_str(), "Failed"))
        {
            CPLError(CE_Failure, CPLE_AppDefined, "LANDFIRE extraction failed on the server.");
            return SURF_FETCH_E_TIMEOUT;
        }
        if(EQUAL(status.c_str(), "Succeeded"))
        {
            downloadUrl = response.GetString("outputFile");
            if(!STARTS_WITH_CI(downloadUrl.c_str(), "https://"))
            {
                CPLError(CE_Failure, CPLE_AppDefined, "Missing or invalid LANDFIRE download URL.");
                return SURF_FETCH_E_TIMEOUT;
            }
            break;
        }
        CPLSleep(dfWait);
    }

    if(downloadUrl.empty())
    {
        CPLError(CE_Failure, CPLE_AppDefined, "LANDFIRE download timed out. "
                 "Try increasing LCP_MAX_DOWNLOAD_TRIES or LCP_DOWNLOAD_WAIT.");
        return SURF_FETCH_E_TIMEOUT;
    }

    m_poResult = fetchSensitiveUrl(downloadUrl.c_str());
    CHECK_HTTP_RESULT("Failed to download LANDFIRE archive.");

    const int nSize = m_poResult->nDataLen;
    VSILFILE *fout;
    const char *pszTmpZip = CPLFormFilename( NULL, 
                                             CPLGenerateTempFilename( "NINJA_LCP_CLIENT" ),
                                             ".zip" );
    fout = VSIFOpenL( pszTmpZip, "w+" );
    if( NULL == fout )
    {
        CPLError(CE_Failure, CPLE_AppDefined, "Failed to create final output file for writing, download failed.");
        CPLHTTPDestroyResult( m_poResult );
        return SURF_FETCH_E_IO_ERR;
    }
    VSIFWriteL( m_poResult->pabyData, nSize, 1, fout );
    VSIFCloseL( fout );

    CPLHTTPDestroyResult( m_poResult );

    /*
    ** Extract the lcp and the prj file, and 'save as'
    */
    char **papszFileList = NULL;
    std::string osPathInZip;
    const char *pszVSIZip = CPLSPrintf( "/vsizip/%s", pszTmpZip );
    CPLDebug("LCP_CLIENT", "Extracting .tif from %s", pszVSIZip);
    papszFileList = VSIReadDirRecursive( pszVSIZip );
    int bFound = FALSE;
    std::string osFullPath;
    for( int i = 0; i < CSLCount( papszFileList ); i++ )
    {
      osFullPath = papszFileList[i];
      if( osFullPath.size() >= 4 &&
          osFullPath.substr(osFullPath.size() - 4) == ".tif" )
      {
        bFound = TRUE;
        break;
      }
    }
    CSLDestroy( papszFileList );
    if( !bFound )
    {
        CPLError(CE_Failure, CPLE_AppDefined, "Failed to find .tif in archive");
        VSIUnlink( pszTmpZip );
        return SURF_FETCH_E_IO_ERR;
    }
    int nError = 0;
    const char *pszFileToFind = osFullPath.c_str();
    nError = ExtractFileFromZip( pszTmpZip, pszFileToFind, filename );
    if( nError )
    {
        CPLError(CE_Failure, CPLE_AppDefined, "Failed to extract .tif from zip.");
        VSIUnlink( pszTmpZip );
        return SURF_FETCH_E_IO_ERR;
    }

    GDALDatasetH hCheckDS = GDALOpen(filename, GA_ReadOnly);
    int nNoDataCount = 0;
    if(hCheckDS != NULL)
    {
        GDALRasterBandH hBand = GDALGetRasterBand(hCheckDS, 1);
        int nPixels = GDALGetRasterXSize(hCheckDS);
        int nLines = GDALGetRasterYSize(hCheckDS);
        double dfNoData = GDALGetRasterNoDataValue(hBand, NULL);

        double *padfScanline;
        padfScanline = (double *) CPLMalloc(sizeof(double) * nPixels);

        for(int i = 0; i < nLines; i++)
        {
            GDALRasterIO(hBand, GF_Read, 0, i, nPixels, 1,
                         padfScanline, nPixels, 1, GDT_Float64, 0, 0);
            for(int j = 0; j < nPixels; j++)
            {
                if(CPLIsEqual(padfScanline[j], dfNoData))
                    nNoDataCount++;
            }
        }
        CPLFree(padfScanline);
        GDALClose(hCheckDS);
    }

    if( !CSLTestBoolean( CPLGetConfigOption( "LCP_KEEP_ARCHIVE", "FALSE" ) ) )
    {
        VSIUnlink( pszTmpZip );
    }

    if(nNoDataCount > 0)
    {
        CPLError(CE_Failure, CPLE_AppDefined, "Final downloaded elevation file contains '%d' noDataValues", nNoDataCount);
    }
    return nNoDataCount;
}

#endif /* WITH_LCP_CLIENT */

