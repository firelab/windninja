const test = require('node:test');
const assert = require('node:assert/strict');
const {readFileSync} = require('node:fs');
const JSZip = require('../../src/gui/map/leaflet/jszip/jszip.min.js');
const flatgeobuf = require('../../src/gui/map/leaflet/flatGeoBuf/flatgeobuf-geojson.min.js');
const {viewer} = require('./viewer');
const {readWindFile, applyWindScale} = viewer(['windField', 'windLegend', 'windPreview'], {JSZip, flatgeobuf});

test('the bundled viewer decodes the archive written by OutputWriter', async () => {
    const bytes = readFileSync(process.env.WINDNINJA_TEST_FGBZ);
    const {field, legend, inputs} = await readWindFile(bytes);
    assert.equal(inputs, null);
    assert.equal(field.count, 4);
    assert.equal(legend.unit, 'mph');
    assert.equal(legend.rows.length, 5);
    const vectors = Array.from(field.features, f => f.properties).sort((a, b) => a.speed - b.speed);
    assert.deepEqual(vectors.map(v => v.speed), [0, 1.25, 1.26, 7.5]);
    assert.equal(vectors[0].calm, true);
    assert.equal(vectors[2].dir, 5);
    const exported = vectors.map(v => v.color);
    applyWindScale(field.features, legend.rows);
    assert.deepEqual(vectors.map(v => v.color), exported);

    // Older WindNinja archives have a bitmap legend but no JSON classes.
    const legacy = await JSZip.loadAsync(bytes);
    legacy.remove('wind_legend.json');
    const fallback = await readWindFile(await legacy.generateAsync({type: 'uint8array'}));
    assert.equal(fallback.field.count, 4);
    assert.equal(fallback.legend.recorded, true);
    assert.ok(fallback.legend.original.size > 0);
    assert.equal(fallback.legend.rows.length, 3);
});

test('missing or ambiguous wind layers are rejected before decoding', async () => {
    const zip = new JSZip();
    await assert.rejects(readWindFile(await zip.generateAsync({type: 'uint8array'})), /one .fgb file/);
    zip.file('first.fgb', 'a').file('second.fgb', 'b');
    await assert.rejects(readWindFile(await zip.generateAsync({type: 'uint8array'})), /one .fgb file/);
});

test('station input metadata reopens independently of the original station files', async () => {
    const zip = await JSZip.loadAsync(readFileSync(process.env.WINDNINJA_TEST_FGBZ));
    const station = {id: 'Ridge', lon: -111, lat: 45, speed: 10, direction: 270,
        heightMeters: 6.1, temperatureC: -4, cloudPercent: 20};
    const time = '2025-05-20T20:00:00Z';
    zip.file('wind_stations.json', JSON.stringify({units: 'mph', validTimeUtc: time,
        stations: [station, {...station, lat: 999}]}));
    const read = async () => readWindFile(await zip.generateAsync({type: 'uint8array'}));
    assert.deepEqual(structuredClone((await read()).inputs), {stations: [station], unit: 'mph', time});
    zip.file('wind_stations.json', 'invalid');
    const recovered = await read();
    assert.equal(recovered.inputs, null);
    assert.equal(recovered.field.count, 4);
});
