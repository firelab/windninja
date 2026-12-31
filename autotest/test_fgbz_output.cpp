// Exercise the actual output consumed by MapLibre without running a solver.
#include <boost/test/unit_test.hpp>
#include <cpl_json.h>
#include <cstdlib>
#include <map>
#include <memory>
#include "OutputWriter.h"
#include "wxStation.h"

namespace
{
struct WindArchive
{
    const std::string path = "/vsimem/wind.fgbz";
    const std::string prefix = "/vsizip/{" + path + "}/wind";

    ~WindArchive() { VSIUnlink(path.c_str()); }

    void write(bool timed, std::vector<wxStation> *stations = nullptr)
    {
        GDALAllRegister();
        OGRSpatialReference utm;
        BOOST_REQUIRE_EQUAL(utm.importFromEPSG(32612), OGRERR_NONE);
        char *wkt = nullptr;
        BOOST_REQUIRE_EQUAL(utm.exportToWkt(&wkt), OGRERR_NONE);
        AsciiGrid<double> speed(3, 2, 500000, 5000000, 100, -9999, 0.0, wkt);
        CPLFree(wkt);
        AsciiGrid<double> direction(speed);
        speed(0, 0) = 1.25; // Exactly on the first class boundary.
        speed(0, 1) = 1.26;
        speed(0, 2) = 7.5; // Above the scale shared with the model field.
        speed(1, 0) = -9999;
        direction(1, 1) = -9999;
        direction(0, 1) = 355;

        OutputWriter writer;
        writer.setSpeedGrid(speed, velocityUnits::milesPerHour);
        writer.setDirGrid(direction);
        writer.setAngleFromNorth(10);
        const double splits[] = {0, 1.25, 2.5, 3.75, 5, 6.25};
        writer.setSplitVals(splits, 6);
        if (timed)
        {
            using namespace boost::local_time;
            time_zone_ptr zone(new posix_time_zone("MST-07"));
            writer.setNinjaTime(local_date_time(boost::gregorian::date(2025, 12, 31),
                                              boost::posix_time::hours(18), zone, false));
            if(!stations) writer.setWxModel("NOMADS-HRRR-CONUS-3-KM");
        }
        if(stations)
            BOOST_REQUIRE(writer.writeFlatGeoBufZip(path, stations));
        else
            BOOST_REQUIRE(writer.write(path, "FlatGeoBufZip"));
    }

    bool hasFile(const std::string &suffix) const
    {
        VSIStatBufL info;
        return VSIStatL((prefix + suffix).c_str(), &info) == 0 && info.st_size > 0;
    }
};
} // namespace

BOOST_FIXTURE_TEST_SUITE(fgbz, WindArchive)

BOOST_AUTO_TEST_CASE(timed_vectors_and_legend)
{
    write(true);
    BOOST_CHECK(hasFile("_legend.bmp"));
    BOOST_CHECK(hasFile("_datetime.bmp"));
    CPLJSONDocument legend;
    BOOST_REQUIRE(legend.Load(prefix + "_legend.json"));
    const auto root = legend.GetRoot();
    BOOST_CHECK_EQUAL(root.GetString("units"), "mph");
    BOOST_CHECK_EQUAL(root.GetString("weatherModel"), "NOMADS-HRRR-CONUS-3-KM");
    BOOST_CHECK_EQUAL(root.GetString("validTimeUtc"), "2026-01-01T01:00:00Z");
    const auto bands = root.GetArray("classes");
    BOOST_REQUIRE_EQUAL(bands.Size(), 5);
    for (int i = 0; i < bands.Size(); ++i)
    {
        BOOST_CHECK_EQUAL(bands[i].GetDouble("upper"), 1.25 * (i + 1));
        const auto color = bands[i].GetString("color");
        BOOST_REQUIRE_EQUAL(color.size(), 7u);
        BOOST_CHECK_EQUAL(color[0], '#');
        if (i) BOOST_CHECK_NE(color, bands[i - 1].GetString("color"));
    }

    using Dataset = std::unique_ptr<void, decltype(&GDALClose)>;
    Dataset ds(GDALOpenEx((prefix + ".fgb").c_str(), GDAL_OF_VECTOR, nullptr, nullptr, nullptr), GDALClose);
    BOOST_REQUIRE(ds);
    const auto layer = GDALDatasetGetLayer(ds.get(), 0);
    BOOST_REQUIRE(layer);
    BOOST_REQUIRE(OGR_L_GetSpatialRef(layer));
    BOOST_CHECK(OSRIsGeographic(OGR_L_GetSpatialRef(layer)));
    // Skip either kind of NoData, but retain the calm cell. Spatial indexing
    // can reorder the features, so match them by their native row and column.
    BOOST_REQUIRE_EQUAL(OGR_L_GetFeatureCount(layer, true), 4);
    std::map<std::string, std::pair<double, int>> expected = {
        {"Cell 0,0", {1.25, 0}}, {"Cell 0,1", {1.26, 1}},
        {"Cell 0,2", {7.5, 4}}, {"Cell 1,2", {0.0, 0}}};
    while (auto raw = OGR_L_GetNextFeature(layer))
    {
        std::unique_ptr<void, decltype(&OGR_F_Destroy)> feature(raw, OGR_F_Destroy);
        const auto field = [raw](const char *key) { return OGR_F_GetFieldIndex(raw, key); };
        const std::string name = OGR_F_GetFieldAsString(raw, field("name"));
        BOOST_REQUIRE(expected.count(name));
        const auto [speed, band] = expected.at(name);
        BOOST_CHECK_SMALL(OGR_F_GetFieldAsDouble(raw, field("speed")) - speed, 1e-8);
        BOOST_CHECK_EQUAL(OGR_F_GetFieldAsInteger(raw, field("dir")), name == "Cell 0,1" ? 5 : 10);
        const std::string style = OGR_F_GetFieldAsString(raw, field("OGR_STYLE"));
        BOOST_CHECK(style.find(bands[band].GetString("color")) != std::string::npos);
        const auto line = OGR_F_GetGeometryRef(raw);
        BOOST_REQUIRE(line);
        BOOST_REQUIRE_EQUAL(OGR_G_GetPointCount(line), 5);
        for (int i = 0; i < 5; ++i)
        {
            BOOST_CHECK_SMALL(OGR_G_GetX(line, i) + 111.0, 0.01);
            BOOST_CHECK_SMALL(OGR_G_GetY(line, i) - 45.1535, 0.01);
        }
        BOOST_CHECK_EQUAL(OGR_G_GetX(line, 1), OGR_G_GetX(line, 3));
        BOOST_CHECK_EQUAL(OGR_G_GetY(line, 1), OGR_G_GetY(line, 3));
        expected.erase(name);
    }
    BOOST_CHECK(expected.empty());

    // CTest can pass this exact archive to the browser-side decoder test.
    const char *fixture = std::getenv("WINDNINJA_TEST_FGBZ");
    if (fixture && *fixture)
        BOOST_REQUIRE_EQUAL(CPLCopyFile(fixture, path.c_str()), 0);
}

BOOST_AUTO_TEST_CASE(station_inputs)
{
    GDALAllRegister();
    const char *dem = "/vsimem/station-dem.tif";
    auto dataset = GDALCreate(GDALGetDriverByName("GTiff"), dem, 3, 2, 1, GDT_Byte, nullptr);
    BOOST_REQUIRE(dataset);
    OGRSpatialReference crs;
    BOOST_REQUIRE_EQUAL(crs.importFromEPSG(32612), OGRERR_NONE);
    GDALSetSpatialRef(dataset, &crs);
    double transform[] = {500000, 100, 0, 5000200, 0, -100};
    GDALSetGeoTransform(dataset, transform);
    GDALClose(dataset);
    std::vector<wxStation> stations(1);
    auto &station = stations.front();
    station.set_stationName("Ridge");
    station.set_location_projected(500050, 5000050, dem);
    VSIUnlink(dem);
    using namespace boost::local_time;
    time_zone_ptr zone(new posix_time_zone("MST-07"));
    for(int hour : {17, 18})
    {
        local_date_time time(boost::gregorian::date(2025, 12, 31), boost::posix_time::hours(hour), zone, false);
        station.set_datetime(time.utc_time());
        station.set_localDateTime(time);
        station.set_currentTimeStep(time);
        station.set_speed(hour, velocityUnits::milesPerHour);
        station.set_direction(270);
        station.set_temperature(-4, temperatureUnits::C);
        station.set_cloudCover(25, coverUnits::percent);
        station.set_height(10, lengthUnits::meters);
    }
    write(true, &stations);
    CPLJSONDocument data;
    BOOST_REQUIRE(data.Load(prefix + "_stations.json"));
    const auto root = data.GetRoot();
    BOOST_CHECK_EQUAL(root.GetString("validTimeUtc"), "2026-01-01T01:00:00Z");
    BOOST_CHECK_EQUAL(root.GetString("units"), "mph");
    const auto rows = root.GetArray("stations");
    BOOST_REQUIRE_EQUAL(rows.Size(), 1);
    const auto row = rows[0];
    BOOST_CHECK_EQUAL(row.GetString("id"), "Ridge");
    BOOST_CHECK_SMALL(row.GetDouble("lon") + 111.0, 0.01);
    BOOST_CHECK_SMALL(row.GetDouble("lat") - 45.1535, 0.01);
    BOOST_CHECK_CLOSE(row.GetDouble("speed"), 18.0, 0.001);
    BOOST_CHECK_EQUAL(row.GetDouble("direction"), 270);
    BOOST_CHECK_EQUAL(row.GetDouble("heightMeters"), 10);
    BOOST_CHECK_CLOSE(row.GetDouble("temperatureC"), -4.0, 0.001);
    BOOST_CHECK_EQUAL(row.GetDouble("cloudPercent"), 25);
}

BOOST_AUTO_TEST_CASE(untimed_output)
{
    write(false);
    BOOST_CHECK(!hasFile("_stations.json"));
    CPLJSONDocument legend;
    BOOST_REQUIRE(legend.Load(prefix + "_legend.json"));
    BOOST_CHECK(!legend.GetRoot()["validTimeUtc"].IsValid());
    BOOST_CHECK(!legend.GetRoot()["weatherModel"].IsValid());
    BOOST_CHECK(!hasFile("_datetime.bmp"));
    BOOST_CHECK(hasFile("_legend.bmp"));
    BOOST_CHECK(hasFile(".fgb"));
}

BOOST_AUTO_TEST_SUITE_END()
