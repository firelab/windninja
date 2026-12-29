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
    const map = {
        getCenter: () => ({lng: -110, lat: 45}), getZoom: () => 4, getPitch: () => 0, getBearing: () => 0,
        jumpTo(view) { this.view = view; },
        on(event, fn) { this[event] = fn; }
    };
    const bridge = {preferences, savePreferences(values) { this.saved = structuredClone(values); }};
    const snapshot = viewer(['windPreview'], {document}).restoreMapPreferences(map, bridge);
    return {controls, map, bridge, snapshot};
}

test('only explicit choices survive restart alongside the last view', () => {
    const {controls, map, bridge} = startup({});
    assert.equal(bridge.saved, undefined);
    controls.basemap.value = 'none';
    controls.basemap.change();
    controls['fire-active'].checked = true;
    controls['fire-active'].change();
    controls.stations.checked = true; // Forced by station selection.
    controls.windOpacity.value = '31';
    controls.windOpacity.input();
    map.getZoom = () => 9.5;
    map.moveend();
    const next = startup(bridge.saved);
    assert.equal(next.map.view.zoom, 9.5);
    assert.equal(next.controls.basemap.value, 'none');
    assert.equal(next.controls['fire-active'].checked, true);
    assert.equal(next.controls.stations.checked, false);
    assert.equal(next.controls.windOpacity.value, 31);
    assert.equal(next.bridge.saved, undefined);
});

test('invalid settings fall back independently', () => {
    const {controls, map} = startup({basemap: 'obsolete', windOpacity: 101, stations: 'false',
        expanded: false, particles: true, lng: 0, lat: 91, zoom: 8, bearing: 0, pitch: 0});
    assert.equal(controls.basemap.value, 'streets');
    assert.equal(controls.windOpacity.value, 94);
    assert.equal(controls.stations.checked, false);
    assert.equal(controls.particles.checked, true);
    assert.equal(controls.layerBody.hidden, true);
    assert.equal(map.view, undefined);
});

test('shutdown uses the terrain target until the animation ends, then respects manual pitch', () => {
    const {controls, map, bridge, snapshot} = startup({});
    map.getPitch = () => 22;
    for (const enabled of [true, false]) {
        controls.terrain.checked = enabled;
        controls.terrain.change();
        assert.equal(bridge.saved.pitch, enabled ? 55 : 0);
        assert.equal(snapshot().pitch, enabled ? 55 : 0);
    }
    map.moveend();
    assert.equal(snapshot().pitch, 22);
});
