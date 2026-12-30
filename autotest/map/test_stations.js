const test = require('node:test');
const assert = require('node:assert/strict');
const {viewer, clock} = require('./viewer');

test('station clicks toggle once during selection, and only inspect history outside selection', async () => {
    const timer = clock();
    const ui = {stations: {checked: false}, stationStatus: {}};
    const calls = [], choices = [], history = [], layers = {};
    let sync, click, points, rows;
    const metadata = [
        {STID: 'A', LONGITUDE: -111, LATITUDE: 45},
        {STID: 'B', LONGITUDE: -110, LATITUDE: 46, STATUS: 'INACTIVE'},
        {STID: 'C', LONGITUDE: null, LATITUDE: 47}
    ];
    const map = {
        addSource() {}, getBounds() {}, setLayoutProperty() {},
        addLayer(layer) { layers[layer.id] = layer; },
        getSource() { return {setData(data) { points = data.features; }}; },
        on(event, ids, callback) { if (event === 'click') click = callback; }
    };
    const bridge = {
        stationSetup: {active: false, selected: [], revision: 7},
        stationSetupChanged: {connect(fn) { sync = fn; }},
        reportStations(version, stations) { rows = stations; },
        chooseStations(version, ids, rectangle) { choices.push([version, Array.from(ids), rectangle]); }
    };
    const page = viewer(['mapSetup'], {
        ...timer, element: id => ui[id], document: {addEventListener() {}},
        maplibregl: {Popup: class { remove() {} }},
        stationUrl: () => 'metadata',
        fetch: async url => { calls.push(url); return {ok: true, json: () => ({STATION: metadata})}; },
        showStationHistory: (map, popup, coordinates, p, period) => history.push([p.id, period])
    });
    const selectBox = page.setupStationLayer(map, {features: []}, bridge);
    assert.equal(timer.size, 0);
    bridge.stationSetup.active = true;
    sync();
    await timer.tick();
    assert.equal(ui.stations.checked, true);
    assert.deepEqual(Array.from(rows, p => p.id), ['A', 'B']);
    assert.equal(layers['station-labels'].layout['text-field'][1], 'id');
    const press = () => click({features: [points[1]]});
    press();
    bridge.stationSetup.selected = ['B'];
    sync();
    assert.equal(points[1].properties.selected, true);
    assert.notEqual(points[0].properties.color, points[1].properties.color);
    press();
    bridge.stationSetup.rectangle = true;
    sync();
    press(); // The rectangle drag must not also toggle the underlying marker.
    selectBox([-111, 45, -110.5, 46]);
    assert.deepEqual(choices, [[7, ['B'], false], [7, ['B'], false], [7, ['A'], true]]);
    assert.deepEqual(history, []);
    assert.deepEqual(calls, ['metadata']);
    const period = {start: 1000, end: 61000};
    bridge.stationSetup = {active: false, revision: 7, selected: ['B'], period};
    sync();
    assert.equal(ui.stations.checked, false);
    ui.stations.checked = true;
    ui.stations.onchange();
    press();
    assert.equal(points[1].properties.color, '#13804b');
    assert.equal(points[0].properties.color, '#1263bd');
    click({features: [points[0]]});
    assert.deepEqual(history, [['B', period], ['A', null]]);
    assert.equal(choices.length, 3);
});

test('24-hour station plots preserve calm, dry and subzero observations without plotting gaps', () => {
    const {stationPoints} = viewer(['stationHistory']);
    const end = Date.parse('2026-01-01T02:00:00Z');
    const observations = {
        date_time: [25, 24, 1, 0, -1].map(h => new Date(end - h * 3600000).toISOString()),
        wind_speed_set_1: [9, 0, null, 1.25, 3],
        wind_gust_set_1: [], wind_gust_set_2: [null, null, 5, null, null],
        air_temp_set_1: [3, -7, -9999, 0, 4],
        relative_humidity_set_1d: [0, 100, 101, -1, 2],
        wind_direction_set_1: [0, 360, 370, 0, 40],
        precip_intervals_set_1d: [0, 0, null, 0.5, 0]
    };
    const values = (key, max) => Array.from(stationPoints(observations, {key, max}, end), p => p.value);
    assert.deepEqual(values('wind_speed'), [0, 1.25]);
    assert.deepEqual(values('wind_gust'), [5]);
    assert.deepEqual(values('air_temp'), [-7, 0]);
    assert.deepEqual(values('relative_humidity', 100), [100]);
    assert.deepEqual(values('wind_direction', 360), [360, 0]);
    assert.deepEqual(values('precip_intervals'), [0, 0.5]);
});

test('panning invalidates bulk selection even when the next lookup fails', async () => {
    const timer = clock();
    const ui = {stations: {checked: true}, stationStatus: {}};
    let move, bounds = 'A', rows, success, choices;
    const map = {
        addSource() {}, getBounds: () => bounds, setLayoutProperty() {}, addLayer() {},
        getSource: () => ({setData() {}}),
        on(event, callback) { if (event === 'moveend') move = callback; }
    };
    const bridge = {
        stationSetup: {active: true, selected: ['A'], revision: 7},
        stationSetupChanged: {connect() {}},
        reportStations(version, stations, ok) {
            rows = Array.from(stations, s => s.id);
            success = ok;
        },
        chooseStations(version, ids) { choices = Array.from(ids); }
    };
    const page = viewer(['mapSetup'], {
        ...timer, element: id => ui[id], document: {addEventListener() {}},
        maplibregl: {Popup: class { remove() {} }},
        stationUrl: id => id,
        fetch: async id => ({ok: id === 'A', json: () => ({
            STATION: [{STID: 'A', LONGITUDE: -111, LATITUDE: 45}]
        })})
    });
    const select = page.setupStationLayer(map, {features: []}, bridge);
    await timer.tick();
    assert.deepEqual(rows, ['A']);
    bounds = 'B';
    move();
    assert.deepEqual(rows, []);
    select([-112, 44, -110, 46]);
    assert.deepEqual(choices, []);
    await timer.tick();
    assert.equal(success, false);
    assert.deepEqual(rows, []);
    assert.deepEqual(bridge.stationSetup.selected, ['A']);
});

test('selected stations wait for a plot choice and request the configured UTC interval', async () => {
    const requests = [];
    const node = () => ({
        children: [], append(...items) { this.children.push(...items); },
        remove() {}, appendChild(child) { this.append(child); },
        setAttribute(name, value) { this[name] = value; }
    });
    const popup = {
        remove() {}, setLngLat() { return this; }, addTo() {}, once() {},
        setDOMContent(panel) { this.panel = panel; return this; }
    };
    const page = viewer(['stationUrl', 'stationHistory'], {
        document: {createElement: node, createElementNS: node},
        fetch: async url => {
            requests.push(new URL(url).searchParams);
            return {ok: true, json: () => ({STATION: [{OBSERVATIONS: observations}]})};
        }
    });
    const start = Date.parse('2025-03-09T08:59:00Z');
    const end = start + 60000;
    const open = period => page.showStationHistory({}, popup, [], {id: 'A'}, period);
    const observations = {
        date_time: [start - 1, start, end, end + 1].map(t => new Date(t).toISOString()),
        wind_speed_set_1: [1, 2, 3, 4]
    };
    open({start, end});
    assert.equal(requests.length, 0);
    await popup.panel.children.at(-1).children[1].onclick();
    assert.equal(requests[0].get('start'), '202503090859');
    assert.equal(requests[0].get('end'), '202503090900');
    assert.equal(requests[0].has('recent'), false);
    const chart = popup.panel.children[3].children[0];
    const dots = chart.children.filter(child => child.cx !== undefined);
    assert.deepEqual(dots.map(dot => dot.cx), [32, 184]);
    open({});
    const buttons = popup.panel.children.at(-1).children;
    assert.equal(buttons[1].disabled, true);
    await buttons[0].onclick();
    await open(null);
    assert.equal(requests[1].get('recent'), '1440');
    assert.equal(requests[2].get('recent'), '1440');
});
