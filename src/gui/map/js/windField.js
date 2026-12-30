'use strict';

// WN_Arrow::asGeometry writes right head, tip, left head, tip, tail.
// Use the transformed shaft, not the integer direction field. Its bearing
// already points downwind and includes the projection's north correction.
function decodeWind(feature) {
    const {geometry, properties} = feature;
    const points = geometry?.coordinates;
    if (geometry?.type !== 'LineString' || points?.length !== 5 ||
        !points.every(([lon, lat]) => Number.isFinite(lon) && Math.abs(lon) <= 180 &&
            Number.isFinite(lat) && Math.abs(lat) <= 85.051129) ||
        !Number.isFinite(properties?.speed) || !Number.isFinite(properties.dir)) {
        throw new Error('Expected WindNinja geographic wind arrows with speed and dir fields.');
    }
    const [right, tip, left, repeatedTip, tail] = points;
    if (tip[0] !== repeatedTip[0] || tip[1] !== repeatedTip[1]) {
        throw new Error('Expected a WindNinja arrow with a repeated tip.');
    }
    // A calm square has equal sides. An arrow's head span is 0.4 times
    // its shaft length. Compare lengths after correcting longitude scale
    // since projection to geographic coordinates can rotate either shape.
    const cosLat = Math.cos(tip[1] * Math.PI / 180);
    const length = (a, b) => Math.hypot((a[0] - b[0]) * cosLat, a[1] - b[1]);
    const shaft = length(tip, tail);
    if (!shaft || Math.abs(tip[0] - tail[0]) > 180) throw new Error('Unsupported wind geometry.');
    const calm = length(right, left) > 0.7 * shaft;
    const color = /c:\s*(#[0-9a-f]{6})/i.exec(properties.OGR_STYLE)?.[1] || '#2274a5';
    const cell = /^Cell (\d+),(\d+)$/.exec(properties.name);
    const stride = cell && !(cell[1] % 2 || cell[2] % 2)
        ? (cell[1] % 4 || cell[2] % 4 ? 2 : 4) : 1;
    let coordinates;
    if (calm) {
        // The export repeats the tip instead of closing the square.
        coordinates = [[right, left, tip, tail, right]];
    } else {
        // Keep WindNinja's speed-class and grid-scaled shaft. Form Jumpster's
        // head in local east/north coordinates so it stays symmetric at latitude.
        const east = (tip[0] - tail[0]) * cosLat;
        const north = tip[1] - tail[1];
        const bearing = Math.atan2(east, north);
        const head = angle => [
            tip[0] + Math.sin(angle) * shaft * 0.37 / cosLat,
            tip[1] + Math.cos(angle) * shaft * 0.37
        ];
        coordinates = [[tail, tip], [head(bearing + 2.5), tip, head(bearing - 2.5)]];
    }
    return {
        type: 'Feature',
        geometry: {type: 'MultiLineString', coordinates},
        properties: {speed: properties.speed, dir: properties.dir, calm, color, stride}
    };
}

class WindField {
    constructor() {
        this.features = [];
        this.indices = [];
        this.bounds = [Infinity, Infinity, -Infinity, -Infinity];
    }

    get count() {
        return this.features.length;
    }

    vectorData(scale) {
        const features = scale === 1 ? this.features : this.features.map(feature => {
            if (feature.properties.calm) return feature;
            const [[tail, tip], [left, , right]] = feature.geometry.coordinates;
            const x = (tail[0] + tip[0]) / 2;
            const y = (tail[1] + tip[1]) / 2;
            const resize = ([lon, lat]) => [x + (lon - x) * scale, y + (lat - y) * scale];
            const end = resize(tip);
            const coordinates = [[resize(tail), end], [resize(left), end, resize(right)]];
            return {...feature, geometry: {type: 'MultiLineString', coordinates}};
        });
        return {type: 'FeatureCollection', features};
    }

    add(feature) {
        const line = decodeWind(feature);
        this.features.push(line);
        // Keep grid indices outside the GeoJSON sent to MapLibre.
        this.indices.push(feature.properties.name);
        const b = this.bounds;
        for (const part of line.geometry.coordinates) {
            for (const [lon, lat] of part) {
                b[0] = Math.min(b[0], lon);
                b[1] = Math.min(b[1], lat);
                b[2] = Math.max(b[2], lon);
                b[3] = Math.max(b[3], lat);
            }
        }
    }
}

if (typeof module !== 'undefined') module.exports = {decodeWind, WindField};
