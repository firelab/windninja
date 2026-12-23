#pragma once

#include <boost/date_time/local_time/local_time.hpp>

// The wall clock repeats during the fall transition. Qualify only that
// interval so both runs have stable names even when written separately.
inline std::string outputTimeOffset(const boost::local_time::local_date_time &time)
{
    if (time.is_not_a_date_time() || !time.zone() || !time.zone()->has_dst())
        return {};
    const auto local = time.local_time();
    if (boost::local_time::local_date_time::check_dst(local.date(), local.time_of_day(), time.zone()) !=
        boost::date_time::ambiguous)
        return {};
    const auto offset = local - time.utc_time();
    return std::string(offset.is_negative() ? "-" : "+") +
           boost::posix_time::to_iso_string(offset.abs()).substr(0, 4);
}
