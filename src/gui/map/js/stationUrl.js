const synopticToken = "33e3c8ee12dc499c86de1f2076a9e9d4";

function stationUrl(bounds) {
    const bbox = [bounds.getWest(), bounds.getSouth(), bounds.getEast(), bounds.getNorth()];
    return 'https://api.synopticdata.com/v2/stations/latest?token=' + synopticToken +
        '&bbox=' + bbox.join(',') + '&network=1,2&output=geojson';
}
