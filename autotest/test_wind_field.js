// Run with node --test autotest/test_wind_field.js (Node 18+).
const test = require('node:test');
const assert = require('node:assert/strict');
const {WindField, decodeWind} = require('../src/gui/map/js/windField.js');

function arrow(x, y, from, speed = 10) {
    const angle = (from + 180) * Math.PI / 180;
    const dx = Math.sin(angle) / 1000, dy = Math.cos(angle) / 1000;
    const tip = [x + dx, y + dy];
    return {
        geometry: {type: 'LineString', coordinates: [
            [x + 0.6 * dx + 0.4 * dy, y + 0.6 * dy - 0.4 * dx],
            tip,
            [x + 0.6 * dx - 0.4 * dy, y + 0.6 * dy + 0.4 * dx],
            tip, [x - dx, y - dy]
        ]},
        properties: {dir: from, speed, OGR_STYLE: 'PEN(c:#ff7f00ff,w:1px)'}
    };
}

test('downwind bearing follows the shaft, even at rounded zero speed', () => {
    for (const from of [0, 90, 180, 270, 315]) {
        const input = arrow(0, 0, from, 0);
        input.properties.dir = 123;
        const {geometry, properties} = decodeWind(input);
        assert.equal(properties.calm, false);
        assert.equal(properties.color, '#ff7f00');
        assert.equal(properties.dir, 123);
        assert.equal(geometry.type, 'MultiLineString');
        const [[tail, tip], [a, joint, b]] = geometry.coordinates;
        assert.deepEqual([tail, tip], [input.geometry.coordinates[4], input.geometry.coordinates[1]]);
        assert.deepEqual(joint, tip);
        for (const head of [a, b]) {
            const dx = head[0] - tip[0], dy = head[1] - tip[1];
            assert.ok(Math.abs(Math.hypot(dx, dy) - 0.002 * 0.37) < 1e-10);
            assert.ok(dx * tip[0] + dy * tip[1] < 0);
        }
    }
});

test('calm square closes in perimeter order after rotation', () => {
    const f = arrow(0, 0, 0, 0);
    f.geometry.coordinates = [[0,-1], [0,1], [-1,0], [0,1], [1,0]];
    const line = decodeWind(f);
    assert.ok(line.properties.calm);
    assert.deepEqual(line.geometry.coordinates, [[[0,-1], [-1,0], [0,1], [1,0], [0,-1]]]);
});

test('native field keeps every cell and records grid-aligned spacing', () => {
    const field = new WindField();
    for (const name of ['Cell 0,4', 'Cell 2,4', 'Cell 1,2', 'Cell 4,3', undefined]) {
        const f = arrow(-110, 45, 90);
        f.properties.name = name;
        field.add(f);
    }
    assert.equal(field.count, 5);
    assert.deepEqual(field.features.map(f => f.properties.stride), [4, 2, 1, 1, 1]);
    assert.ok(field.bounds[0] < -110 && field.bounds[2] > -110);
    assert.ok(field.bounds[1] < 45 && field.bounds[3] > 45);
});

test('reject projected, malformed and nonfinite inputs', () => {
    assert.throws(() => decodeWind(arrow(500000, 4000000, 90)));
    assert.throws(() => decodeWind(arrow(0, 0, 90, NaN)));
    assert.throws(() => decodeWind({geometry: {type: 'Point'}}));
});

const {FlowGrid, WindTracer} = require('../src/gui/map/js/windFlow.js');

function flowGrid(direction, speed = 10, count = 4) {
    const field = new WindField();
    for (let i = 0; i < count; i++) {
        const row = Math.floor(i / 2), col = i % 2;
        // Rotate grid axes so increasing column points north and row points west.
        const f = arrow(-row * 0.01, col * 0.01, direction(col), speed);
        f.properties.name = 'Cell ' + row + ',' + col;
        field.add(f);
    }
    return new FlowGrid(field);
}

test('flow follows the exported downwind shaft on a rotated grid', () => {
    const grid = flowGrid(() => 270);
    const wind = grid.sample(0.25, 0.75);
    assert.ok(Math.abs(wind.lon + 0.0075) < 1e-10);
    assert.ok(Math.abs(wind.lat - 0.0025) < 1e-10);
    assert.ok(Math.abs(wind.dx) < 1e-8);
    assert.ok(wind.dy < 0);
    assert.equal(grid.sample(1.1, 0.5), null);
});

test('flow blends components across north and skips missing and stationary patches', () => {
    const wind = flowGrid(col => col ? 359 : 1).sample(0.5, 0.5);
    assert.ok(wind.dx < 0);
    assert.ok(Math.abs(wind.dy) < 1e-5);
    assert.equal(flowGrid(() => 90, 5, 3).sample(0.5, 0.5), null);
    assert.equal(flowGrid(() => 90, 0).patches.length, 0);
});

test('vector length scales about the cell center without changing the native field', () => {
    const field = new WindField();
    field.add(arrow(-110, 45, 315));
    const calm = arrow(0, 0, 0, 0);
    calm.geometry.coordinates = [[0,-1], [0,1], [-1,0], [0,1], [1,0]];
    field.add(calm);
    const original = structuredClone(field.features);
    for (const scale of [2, 0.5, 1]) {
        const [line, square] = field.vectorData(scale).features;
        assert.deepEqual(square, original[1]);
        assert.deepEqual(line.properties, original[0].properties);
        const expected = original[0].geometry.coordinates.flat();
        line.geometry.coordinates.flat().forEach(([x, y], i) => {
            assert.ok(Math.abs(x + 110 - (expected[i][0] + 110) * scale) < 1e-12);
            assert.ok(Math.abs(y - 45 - (expected[i][1] - 45) * scale) < 1e-12);
        });
    }
    assert.deepEqual(field.features, original);
});

test('particle density scales the zoom-dependent count independently of speed', () => {
    const tracer = new WindTracer({getContext() {}}, {on() {}});
    assert.equal(tracer.particleCount(1000, 500, 11), 400);
    assert.equal(tracer.particleCount(1000, 500, 18), 1800);
    tracer.density = 0.25;
    tracer.speed = 3;
    assert.equal(tracer.particleCount(1000, 500, 11), 100);
    assert.equal(tracer.particleCount(1000, 500, 18), 450);
});

test('speed scales travel while sampling intermediate cells and stopping at gaps', () => {
    const tracer = new WindTracer({getContext() {}}, {on() {}});
    const wind = {dx: 1, dy: 0, lat: 0};
    const samples = [];
    tracer.grid = {sample(x) { samples.push(x); return x < 1 ? wind : null; }};
    const p = {x: 0, y: 0, wind};
    tracer.speed = 0.5;
    assert.ok(tracer.advance(p, 0.2));
    tracer.speed = 3;
    assert.equal(tracer.advance(p, 2), false);
    assert.deepEqual(samples, [0.1, 0.55, 1]);
});

test('speed raster preserves rotated cell centers, missing cells and calm colors', () => {
    const field = new WindField();
    // Increasing row points west and increasing column points north.
    for (const i of [8, 5, 3, 7, 0, 2, 6, 1]) {
        const row = Math.floor(i / 3), col = i % 3;
        const f = arrow(-row, col, 90);
        f.properties.name = 'Cell ' + (row + 5) + ',' + (col + 8);
        f.properties.OGR_STYLE = 'c:#12340' + i;
        if (!i) {
            f.properties.speed = 0;
            f.geometry.coordinates = [[0,-0.1], [0,0.1], [-0.1,0], [0,0.1], [0.1,0]];
        }
        field.add(f);
    }
    const {width, height, pixels, coordinates} = field.speedRaster();
    assert.deepEqual([width, height], [3, 3]);
    assert.deepEqual(coordinates, [[-2.5,-0.5], [-2.5,2.5], [0.5,2.5], [0.5,-0.5]]);
    const pixel = i => Array.from(pixels.slice(i * 4, i * 4 + 4));
    assert.deepEqual(pixel(0), [18, 52, 6, 255]);
    assert.deepEqual(pixel(4), [0, 0, 0, 0]);
    assert.deepEqual(pixel(6), [18, 52, 0, 255]);
    assert.deepEqual(pixel(8), [18, 52, 2, 255]);
});

test('raster rejects unlocated cells and unsafe grid extents before allocating pixels', () => {
    const field = new WindField();
    field.add(arrow(0, 0, 0));
    assert.throws(() => field.speedRaster(), /indices/);
    field.indices[0] = 'Cell 0,0';
    assert.throws(() => field.speedRaster(), /neighboring/);
    const f = arrow(1, 1, 0);
    f.properties.name = 'Cell 999999,999999';
    field.add(f);
    assert.throws(() => field.speedRaster(), /size limit/);
});
