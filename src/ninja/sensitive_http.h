#pragma once

#include "cpl_conv.h"
#include "cpl_error.h"
#include "cpl_http.h"

// GDAL can log the complete URL, including query credentials, even when
// WindNinja doesn't. Scope suppression to this request on the calling thread.
// Callers report failures without echoing the server response or curl error.
inline CPLHTTPResult* fetchSensitiveUrl(const char* url)
{
    CPLConfigOptionSetter debug("CPL_DEBUG", "OFF", false);
    CPLConfigOptionSetter verbose("CPL_CURL_VERBOSE", "NO", false);
    CPLErrorHandlerPusher quiet(CPLQuietErrorHandler);
    return CPLHTTPFetch(url, nullptr);
}
