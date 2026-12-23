#pragma once

#include "cpl_json.h"
#include <cmath>

// JSON nulls become numeric zero in GDAL's ToDouble(). Check the original
// samples before writing CSV, where missing and measured zero look identical.
inline bool validStationObservations(const CPLJSONObject &station, bool latest)
{
    const auto speed = station.GetArray("wind_speed");
    const auto direction = station.GetArray("wind_direction");
    const auto temperature = station.GetArray("air_temp");
    const auto times = station.GetArray("date_times");
    const int count = latest ? 1 : speed.Size();
    if (!count || speed.Size() < count || temperature.Size() < count || (!latest && times.Size() != count))
        return false;

    using Type = CPLJSONObject::Type;
    const auto numeric = [](const CPLJSONObject &value) {
        const auto type = value.GetType();
        return (type == Type::Integer || type == Type::Long || type == Type::Double) &&
               std::isfinite(value.ToDouble()) && value.ToDouble() != -9999;
    };
    for (int i = 0; i < count; ++i)
    {
        if (!numeric(speed[i]) || speed[i].ToDouble() < 0 || !numeric(temperature[i]))
            return false;
        if (!latest && (times[i].GetType() != Type::String || times[i].ToString().empty()))
            return false;
        // Synoptic reports null direction for calm winds.
        if (speed[i].ToDouble() == 0 && (i >= direction.Size() || direction[i].GetType() == Type::Null))
            continue;
        if (i >= direction.Size() || !numeric(direction[i]) || direction[i].ToDouble() < 0 ||
            direction[i].ToDouble() > 360)
            return false;
    }
    return true;
}
