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

const {FlowGrid} = require('../src/gui/map/js/windFlow.js');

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
