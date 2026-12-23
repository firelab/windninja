#include "output_time.h"
#include "station_observations.h"
#include <boost/test/unit_test.hpp>
#include <cpl_conv.h>

BOOST_AUTO_TEST_SUITE(station_inputs)

BOOST_AUTO_TEST_CASE(repeated_hour)
{
    boost::local_time::tz_database db;
    db.load_from_file(std::string(CPLGetConfigOption("WINDNINJA_DATA", ".")) + "/date_time_zonespec.csv");
    const auto zone = db.time_zone_from_region("America/Denver");
    BOOST_REQUIRE(zone);
    const auto suffix = [&](int hour) {
        const boost::posix_time::ptime utc({2025, 11, 2}, boost::posix_time::hours(hour));
        return outputTimeOffset(boost::local_time::local_date_time(utc, zone));
    };
    BOOST_CHECK(suffix(6).empty());
    BOOST_CHECK_EQUAL(suffix(7), "-0600");
    BOOST_CHECK_EQUAL(suffix(8), "-0700");
    BOOST_CHECK(suffix(9).empty());
}

BOOST_AUTO_TEST_CASE(missing_observations)
{
    CPLJSONDocument doc;
    BOOST_REQUIRE(doc.LoadMemory(R"({"wind_speed":[0,5],"wind_direction":[null,90],
        "air_temp":[0,-3],"date_times":["2025-05-20T20:00:00Z","2025-05-20T21:00:00Z"]})"));
    BOOST_CHECK(validStationObservations(doc.GetRoot(), false));
    for (const auto &row : {
             R"({"wind_speed":[null],"wind_direction":[90],"air_temp":[0]})",
             R"({"wind_speed":[5],"wind_direction":[null],"air_temp":[0]})",
             R"({"wind_speed":[5],"wind_direction":[90],"air_temp":[null]})"})
    {
        CPLJSONDocument bad;
        BOOST_REQUIRE(bad.LoadMemory(row));
        BOOST_CHECK(!validStationObservations(bad.GetRoot(), true));
    }
}

BOOST_AUTO_TEST_SUITE_END()
