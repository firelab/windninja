const test = require('node:test');
const assert = require('node:assert/strict');
const {viewer, clock} = require('./viewer');

test('hotspot and incident windows use UTC across the year boundary', () => {
    const {fireFeeds} = viewer(['fireLayers']);
    const feeds = fireFeeds(Date.parse('2026-01-02T03:04:05Z'));
    assert.match(feeds.modis.where, /ACQ_DATE >= TIMESTAMP '2025-12-31 03:04:05'/);
    assert.match(feeds.viirs.where, /acq_time >= TIMESTAMP '2025-12-31 03:04:05'/);
    assert.match(feeds.recent.where, /FireDiscoveryDateTime >= TIMESTAMP '2025-12-26 03:04:05'/);
    assert.match(feeds.recent.where, /OR FireOutDateTime >= TIMESTAMP '2025-12-26 03:04:05'/);
});

test('ArcGIS requests retain the visible bounds and retrieve subsequent pages', async () => {
    const offsets = [];
    const {fireFeeds, fetchFireData} = viewer(['fireLayers'], {fetch: async url => {
        const params = new URLSearchParams(url.split('?')[1]);
        assert.equal(params.get('geometry'), '-115,41,-110,45');
        assert.equal(params.get('outSR'), '4326');
        offsets.push(params.get('resultOffset'));
        return {ok: true, json: () => ({features: [offsets.length], exceededTransferLimit: offsets.length === 1})};
    }});
    const result = await fetchFireData(fireFeeds(Date.now()).viirs, [-115, 41, -110, 45]);
    assert.deepEqual(offsets, ['0', '2000']);
    assert.deepEqual(Array.from(result.rows), [1, 2]);
    assert.equal(result.partial, false);
});

test('active incidents own perimeters, take precedence over recent duplicates, and survive perimeter failures', async () => {
    const timer = clock();
    const ui = {}, sources = {};
    function element(id) {
        return ui[id] ??= {
            listeners: [], parentElement: {style: {setProperty() {}}},
            addEventListener(event, fn) { this.listeners.push(fn); }
        };
    }
    function toggle(id, checked) {
        const input = ui['fire-' + id];
        input.checked = checked;
        input.listeners.forEach(fn => fn());
    }
    const incident = {attributes: {IncidentName: 'Ridge', IrwinID: 'abc'}, geometry: {x: -110, y: 45}};
    const perimeter = {type: 'Feature', geometry: {type: 'Polygon',
        coordinates: [[[-110, 45], [-111, 45], [-111, 46], [-110, 45]]]}};
    let fail = false;
    const page = viewer(['fireLayers'], {
        ...timer, element, setInterval() {}, document: {addEventListener() {}},
        fetch: async url => {
            const polygon = url.includes('Perimeters_Current');
            return {ok: !(polygon && fail), json: () => ({features: [polygon ? perimeter : incident]})};
        }
    });
    page.setupFireLayers({
        addLayer() {}, on() {}, once() {}, getZoom: () => 8,
        getBounds: () => ({getWest: () => -112, getSouth: () => 44, getEast: () => -109, getNorth: () => 47}),
        addSource(id, source) { sources[id] = source.data.features; },
        getSource(id) { return {setData(data) { sources[id] = data.features; }}; }
    });
    assert.equal(timer.size, 0);
    toggle('recent', true);
    toggle('active', true);
    await timer.tick();
    assert.equal(ui['fire-active-status'].textContent, '');
    assert.equal(ui['fire-recent-status'].textContent, '');
    assert.equal(sources.fire.length, 1);
    assert.equal(sources.fire[0].properties.name, 'Ridge');
    assert.equal(sources.fire[0].properties.layer, 'active');
    assert.equal(sources['fire-perimeters'][0], perimeter);
    toggle('active', false);
    assert.equal(sources.fire[0].properties.layer, 'recent');
    assert.equal(sources['fire-perimeters'].length, 0);
    fail = true;
    toggle('active', true);
    await timer.tick();
    assert.equal(sources.fire[0].properties.layer, 'active');
    assert.match(ui['fire-perimeters-status'].textContent, /unavailable/i);
    toggle('active', false);
    fail = false;
    toggle('active', true);
    const pending = timer.tick();
    toggle('active', false);
    await pending;
    assert.equal(sources['fire-perimeters'].length, 0);
    assert.equal(sources.fire[0].properties.layer, 'recent');
});
