const synopticToken = "33e3c8ee12dc499c86de1f2076a9e9d4";

function stationUrl(bounds) {
    const bbox = [bounds.getWest(), bounds.getSouth(), bounds.getEast(), bounds.getNorth()];
    return 'https://api.synopticdata.com/v2/stations/metadata?token=' + synopticToken +
        '&bbox=' + bbox.join(',') + '&network=1,2';
}

function stationHistoryUrl(id, period) {
    const stamp = time => new Date(time).toISOString().slice(0, 16).replace(/\D/g, '');
    const range = period ? '&start=' + stamp(period.start) + '&end=' + stamp(period.end) : '&recent=1440';
    return 'https://api.synopticdata.com/v2/stations/timeseries?token=' + synopticToken +
        '&stid=' + encodeURIComponent(id) + range + '&obtimezone=utc&units=metric' +
        '&vars=wind_speed,wind_gust,wind_direction,relative_humidity,air_temp,precip&precip=1';
}
