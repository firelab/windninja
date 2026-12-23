const test = require('node:test');
const assert = require('node:assert/strict');
const {viewer} = require('./viewer');
const {legendClasses, applyWindScale, readLegend, speedRange} = viewer(['windLegend']);

test('model winds share inclusive simulation cutoffs, skip repeated classes and clamp overflow', () => {
    const classes = [0, 1.25, 1.25, 5, 10].map((upper, i) => ({upper, color: '#' + i + '12345'}));
    const rows = legendClasses({classes});
    const features = [0, 1.25, 1.26, 5, 10, 12].map(speed => ({properties: {speed}}));
    assert.equal(rows.length, 4);
    assert.equal(applyWindScale(features.slice(0, 5), rows), false);
    assert.equal(applyWindScale(features, rows), true);
    assert.deepEqual(features.map(f => f.properties.color),
        ['#012345', '#112345', '#312345', '#312345', '#412345', '#412345']);
    assert.equal(speedRange(1.21, 1.24, ' – '), '1.2');
    assert.equal(speedRange(1.21, 1.26, ' – '), '1.2 – 1.3');
});

test('invalid thresholds or colors fall back to recorded ranges without inventing classes', async () => {
    const band = {color: '#123456', upper: 2};
    assert.equal(legendClasses({classes: [band, {...band, upper: 1}]}), null);
    assert.equal(legendClasses({classes: [{...band, color: 'invalid'}]}), null);
    const zip = {file: () => []};
    const features = [2.1, 1.3, 1.5].map(speed => ({properties: {speed, color: band.color}}));
    const result = await readLegend(zip, {features});
    assert.equal(result.recorded, true);
    assert.equal(result.rows[0].low, 1.3);
    assert.equal(result.rows[0].high, 2.1);
});
