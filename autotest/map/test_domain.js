const test = require('node:test');
const assert = require('node:assert/strict');
const {viewer} = require('./viewer');

test('DEM drag direction does not change geographic bounds or swap longitude and latitude', () => {
    const {domainBounds, domainCorners} = viewer(['mapSetup']);
    const northwest = {lng: -115, lat: 49}, southeast = {lng: -113, lat: 45};
    for (const [start, end] of [[northwest, southeast], [southeast, northwest]]) {
        const bounds = domainBounds(start, end);
        assert.deepEqual(Array.from(bounds), [-115, 45, -113, 49]);
        assert.deepEqual(Array.from(domainCorners(bounds), xy => Array.from(xy)),
            [[-115, 45], [-115, 49], [-113, 49], [-113, 45]]);
    }
});

test('replacing or clearing a DEM removes its old raster and keeps wind above the image', () => {
    let ready, image, layer, before;
    const controls = {showDem: {checked: true}, demStatus: {}, demOpacity: {value: '78'}};
    const {setupDemOverlay} = viewer(['mapSetup'], {element: id => controls[id]});
    setupDemOverlay({
        getSource: () => image, getLayer: () => layer,
        removeLayer() { layer = null; },
        removeSource() { assert.equal(layer, null); image = null; },
        addSource(id, source) { assert.ok(!image); image = source; },
        addLayer(value, anchor) { layer = value; before = anchor; },
        setLayoutProperty() {}
    }, {demReady: {connect(fn) { ready = fn; }}, requestDem() {}});
    const corners = [[-115, 49], [-113, 49], [-113, 45], [-115, 45]];
    ready({url: 'first', corners});
    ready({url: 'second', corners});
    assert.equal(image.url, 'second');
    assert.deepEqual(image.coordinates, corners);
    assert.equal(before, 'wind-halo');
    assert.equal(layer.paint['raster-opacity'], 0.78);
    ready({});
    assert.equal(image, null);
    assert.equal(controls.showDem.disabled, true);
});
