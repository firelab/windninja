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
    const controls = {demLayer: {}, showDem: {checked: true}, demStatus: {}, demPercent: {}, demOpacity: {value: '42'}};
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
    ready({name: 'unavailable'});
    assert.equal(controls.demLayer.hidden, true);
    ready({url: 'first', corners});
    assert.equal(controls.demLayer.hidden, false);
    controls.showDem.checked = false;
    controls.showDem.onchange();
    assert.equal(controls.demOpacity.disabled, true);
    assert.equal(controls.demLayer.hidden, false);
    assert.equal(controls.demPercent.textContent, '42%');
    assert.equal(layer.paint['raster-opacity'], 0.42);
    ready({url: 'second', corners});
    assert.equal(controls.demOpacity.disabled, true);
    assert.equal(image.url, 'second');
    assert.deepEqual(image.coordinates, corners);
    assert.equal(before, 'wind-halo');
    assert.equal(layer.paint['raster-opacity'], 0.42);
    ready({});
    assert.equal(image, null);
    assert.equal(controls.demLayer.hidden, true);
    assert.equal(controls.showDem.disabled, true);
});

test('box measurements follow parallels and meridians and label both units', () => {
    const {domainCorners, domainMeasurements, distanceLabel} = viewer(['mapSetup']);
    const [west, north] = domainMeasurements(domainCorners([-115, 59, -114, 60]));
    assert.deepEqual(Array.from(west.position), [-115, 59.5]);
    assert.deepEqual(Array.from(north.position), [-114.5, 60]);
    assert.ok(Math.abs(west.meters - 111404) < 2);
    assert.ok(Math.abs(north.meters - 55800) < 1);
    assert.equal(distanceLabel(1609.344), '1.0 mi\n1.6 km');
    assert.equal(distanceLabel(20), '<0.1 mi\n<0.1 km');
});

test('long meridian selections match the WGS84 inverse distance', () => {
    const {domainCorners, domainMeasurements, distanceLabel} = viewer(['mapSetup']);
    const [west] = domainMeasurements(domainCorners([0, 10, 1, 30]));
    // geod +ellps=WGS84 -I with endpoints 10 0 30 0.
    assert.ok(Math.abs(west.meters - 2214258.565) < 0.1);
    assert.match(distanceLabel(west.meters), /2214\.3 km/);
});

test('DEM measurements follow the projected raster dimensions starting at NE', () => {
    const {domainMeasurements} = viewer(['mapSetup']);
    const corners = [[-114, 48], [-114.01, 47], [-115.01, 47], [-115, 48]];
    const edges = domainMeasurements(corners, [22200, 27600]);
    assert.deepEqual(Array.from(edges, edge => edge.meters), [27600, 22200]);
    assert.deepEqual(Array.from(edges[0].position), [-115.005, 47.5]);
    assert.deepEqual(Array.from(edges[1].position), [-114.5, 48]);
});

test('measurements follow the selection, then the DEM boundary and its visibility', () => {
    const markers = new Set();
    class Marker {
        constructor({element}) { this.node = element; }
        getElement() { return this.node; }
        setLngLat(point) { this.point = point; return this; }
        addTo() { markers.add(this); return this; }
        remove() { markers.delete(this); }
    }
    const controls = {boundaryRow: {}, boundary: {checked: true}, setupTools: {}, fitDomain: {}, drawHint: {}};
    const page = viewer(['mapSetup'], {
        element: id => controls[id], document: {createElement: () => ({})},
        maplibregl: {Marker, LngLatBounds: class { extend() {} }}, mapPadding() {}
    });
    page.setupDemOverlay = page.setupStationLayer = () => {};
    let sync;
    const bridge = {
        setup: {box: [-115, 59, -114, 60], dem: []},
        setupChanged: {connect(fn) { sync = fn; }},
        stationSetup: {}, stationSetupChanged: {connect() {}}
    };
    page.setupMapInputs({
        getCanvas: () => ({style: {}, addEventListener() {}}),
        addSource() {}, addLayer() {}, on() {}, fitBounds() {}, setLayoutProperty() {},
        getSource: () => ({setData() {}})
    }, bridge);
    assert.equal(markers.size, 2);
    assert.equal(controls.boundaryRow.hidden, true);
    assert.match([...markers][1].node.textContent, /55\.8 km/);
    bridge.setup = {box: [], dem: [[-114, 60], [-114, 59], [-115, 59], [-115, 60]],
        demMeters: [55000, 111000]};
    sync();
    assert.equal(markers.size, 2);
    assert.match([...markers][0].node.textContent, /111\.0 km/);
    assert.equal(controls.boundaryRow.hidden, false);
    controls.boundary.checked = false;
    controls.boundary.onchange();
    assert.equal(markers.size, 0);
    controls.boundary.checked = true;
    controls.boundary.onchange();
    assert.equal(markers.size, 2);
    bridge.setup = {box: [], dem: []};
    sync();
    assert.equal(controls.boundaryRow.hidden, true);
});
