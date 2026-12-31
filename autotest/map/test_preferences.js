const test = require('node:test');
const assert = require('node:assert/strict');
const {viewer} = require('./viewer');

function startup(preferences) {
    const controls = {};
    const document = {getElementById(id) {
        return controls[id] ??= {
            type: 'checkbox', checked: false,
            addEventListener(event, fn) { this[event] = fn; },
            setAttribute() {}
        };
    }};
    Object.assign(document.getElementById('basemap'), {
        type: 'select-one', options: [{value: 'streets'}, {value: 'none'}], value: 'streets'
    });
    Object.assign(document.getElementById('windOpacity'), {type: 'range', min: 0, max: 100, value: 94});
    for (const id of ['particleSpeed', 'particleDensity', 'modelParticleSpeed', 'modelParticleDensity'])
        Object.assign(document.getElementById(id), {type: 'range', min: 25, max: 300, value: 100});
    for (const id of ['particleThickness', 'modelParticleThickness'])
        Object.assign(document.getElementById(id), {type: 'range', min: 50, max: 300, value: 100});
    for (const id of ['windRasterOpacity', 'modelRasterOpacity'])
        Object.assign(document.getElementById(id), {type: 'range', min: 0, max: 100, value: 65});
    document.getElementById('map').clientWidth = 900;
    document.getElementById('layers').offsetWidth = 240;
    document.getElementById('runBar').hidden = true;
    const map = {
        fitBounds(bounds, options) { this.view = structuredClone({bounds, ...options}); }
    };
    const bridge = {preferences, savePreferences(values) { this.saved = structuredClone(values); }};
    const window = {};
    viewer(['windPreview'], {document, window}).initializeMapView(map, bridge);
    const snapshot = window.mapPreferenceSnapshot;
    return {controls, map, bridge, snapshot};
}

test('only explicit choices survive restart', () => {
    const {controls, bridge} = startup({});
    assert.equal(bridge.saved, undefined);
    controls.basemap.value = 'none';
    controls.basemap.change();
    controls['fire-active'].checked = true;
    controls['fire-active'].change();
    controls.stations.checked = true; // Forced by station selection.
    controls.windOpacity.value = '31';
    controls.windOpacity.input();
    controls.particleDensity.value = '150';
    controls.particleDensity.input();
    controls.particleSpeed.value = '75';
    controls.particleSpeed.input();
    controls.modelParticles.checked = true;
    controls.modelParticles.change();
    controls.modelParticleSpeed.value = '125';
    controls.modelParticleSpeed.input();
    controls.particleThickness.value = '75';
    controls.particleThickness.input();
    controls.modelParticleThickness.value = '200';
    controls.modelParticleThickness.input();
    const next = startup(bridge.saved);
    assert.equal(next.controls.particleThickness.value, 75);
    assert.equal(next.controls.modelParticleThickness.value, 200);
    assert.equal(next.controls.modelParticles.checked, true);
    assert.equal(next.controls.modelParticleSpeed.value, 125);
    assert.equal(next.controls.particleDensity.value, 150);
    assert.equal(next.controls.particleSpeed.value, 75);
    assert.equal(next.controls.basemap.value, 'none');
    assert.equal(next.controls['fire-active'].checked, true);
    assert.equal(next.controls.stations.checked, false);
    assert.equal(next.controls.windOpacity.value, 31);
    assert.equal(next.bridge.saved, undefined);
});

test('invalid settings fall back independently', () => {
    const {controls} = startup({basemap: 'obsolete', windOpacity: 101, stations: 'false',
        expanded: false, particles: true, lng: 0, lat: 91, zoom: 8, bearing: 0, pitch: 0});
    assert.equal(controls.basemap.value, 'streets');
    assert.equal(controls.windOpacity.value, 94);
    assert.equal(controls.stations.checked, false);
    assert.equal(controls.particles.checked, true);
    assert.equal(controls.layerBody.hidden, true);
});

test('startup fits CONUS and discards legacy camera settings even with terrain enabled', () => {
    const camera = {lng: -110, lat: 45, zoom: 13, pitch: 55, bearing: 30};
    const {controls, map, bridge, snapshot} = startup({...camera, expanded: true, terrain: true});
    assert.equal(controls.terrain.checked, true);
    assert.deepEqual(map.view, {
        bounds: [[-125, 24], [-66.5, 49.5]], pitch: 0, bearing: 0, duration: 0,
        padding: {top: 24, bottom: 24, left: 24, right: 264}
    });
    const collapsed = startup({expanded: false});
    assert.equal(collapsed.map.view.padding.right, 24);
    assert.deepEqual(collapsed.map.view.bounds, map.view.bounds);
    controls.basemap.change();
    for (const key of Object.keys(camera)) {
        assert.equal(key in snapshot(), false);
        assert.equal(key in bridge.saved, false);
    }
});

test('raster visibility and opacity are independent of the arrow layers', () => {
    const {controls, bridge} = startup({});
    controls.modelRaster.checked = true;
    controls.modelRaster.change();
    controls.windRasterOpacity.value = '42';
    controls.windRasterOpacity.input();
    const next = startup(bridge.saved).controls;
    assert.equal(next.modelRaster.checked, true);
    assert.equal(next.model.checked, false);
    assert.equal(next.windRaster.checked, false);
    assert.equal(next.windRasterOpacity.value, 42);
    assert.equal(next.modelRasterOpacity.value, 65);
});
