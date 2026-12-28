#ifndef WINDNINJA_DEMFOOTPRINT_H
#define WINDNINJA_DEMFOOTPRINT_H

#include <QSizeF>
#include <array>
#include <cmath>
#include <gdal.h>

struct DemFootprint
{
    QSizeF sizeMeters;
    double areaSquareMeters;
    std::array<double, 8> corners;
};

inline DemFootprint demFootprint(double transform[6], int columns, int rows, double metersPerUnit)
{
    // The pixel vectors need not be perpendicular, so area uses their determinant.
    const double width = columns * std::hypot(transform[1], transform[4]) * metersPerUnit;
    const double height = rows * std::hypot(transform[2], transform[5]) * metersPerUnit;
    const double cellArea = std::abs(transform[1] * transform[5] - transform[2] * transform[4]);
    DemFootprint footprint{QSizeF(width, height), cellArea * columns * rows * metersPerUnit * metersPerUnit, {}};

    // MapBridge expects outer pixel corners clockwise from the upper right.
    auto &xy = footprint.corners;
    GDALApplyGeoTransform(transform, columns, 0, &xy[0], &xy[1]);
    GDALApplyGeoTransform(transform, columns, rows, &xy[2], &xy[3]);
    GDALApplyGeoTransform(transform, 0, rows, &xy[4], &xy[5]);
    GDALApplyGeoTransform(transform, 0, 0, &xy[6], &xy[7]);
    return footprint;
}

#endif
