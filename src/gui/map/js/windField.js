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

    cellCenter(index) {
        const {geometry, properties} = this.features[index];
        const points = geometry.coordinates[0];
        const [x, y] = points[0];
        const [u, v] = points[properties.calm ? 2 : 1];
        return [(x + u) / 2, (y + v) / 2];
    }

    speedRaster() {
        let west = Infinity, east = -Infinity, south = Infinity, north = -Infinity;
        const cells = this.indices.map(name => {
            const match = /^Cell (\d+),(\d+)$/.exec(name);
            if (!match) throw new Error('Missing wind grid indices.');
            const row = Number(match[1]), col = Number(match[2]);
            west = Math.min(west, col);
            east = Math.max(east, col);
            south = Math.min(south, row);
            north = Math.max(north, row);
            return [row, col];
        });
        const width = east - west + 1, height = north - south + 1;
        if (width > 8192 || height > 8192 || width * height > 16777216)
            throw new Error('Wind grid exceeds the raster preview size limit.');

        // WindNinja rows increase northward. Canvas rows increase downward.
        const indices = new Int32Array(width * height).fill(-1);
        const pixels = new Uint8ClampedArray(width * height * 4);
        cells.forEach(([row, col], index) => {
            const offset = (north - row) * width + col - west;
            indices[offset] = index;
            const rgb = parseInt(this.features[index].properties.color.slice(1), 16);
            pixels[4 * offset] = rgb >> 16;
            pixels[4 * offset + 1] = (rgb >> 8) & 255;
            pixels[4 * offset + 2] = rgb & 255;
            pixels[4 * offset + 3] = 255;
        });

        // Extrapolate half a cell past the outer centers using local grid axes.
        // The nearest valid neighbors also handle clipped or missing corners.
        const corner = (x, y) => {
            let best = Infinity, result;
            cells.forEach(([row, col], index) => {
                const i = col - west, j = north - row;
                const dx = x - i, dy = y - j;
                const distance = dx * dx + dy * dy;
                if (distance >= best) return;
                const offset = j * width + i;
                const sx = i + 1 < width && indices[offset + 1] >= 0 ? 1 : -1;
                const sy = j + 1 < height && indices[offset + width] >= 0 ? 1 : -1;
                if (i + sx < 0 || j + sy < 0) return;
                const across = indices[offset + sx], down = indices[offset + sy * width];
                if (across < 0 || down < 0) return;
                const a = this.cellCenter(index), b = this.cellCenter(across), c = this.cellCenter(down);
                result = a.map((v, k) => v + dx * sx * (b[k] - v) + dy * sy * (c[k] - v));
                best = distance;
            });
            if (!result) throw new Error('Wind grid needs neighboring rows and columns.');
            return result;
        };
        const coordinates = [corner(-0.5, -0.5), corner(width - 0.5, -0.5),
            corner(width - 0.5, height - 0.5), corner(-0.5, height - 0.5)];
        return {width, height, pixels, coordinates};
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
