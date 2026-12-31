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
    const open = period => page.showStationHistory({}, popup, [], {id: 'A'}, period, 'America/Denver');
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
    assert.match(popup.panel.children[2].textContent, /01:59 MST – 2025-03-09 03:00 MDT/);
    assert.match(dots[0].children[0].textContent, /01:59 MST \(2025-03-09 08:59 UTC\)/);
    assert.ok(chart.children.some(item => item.textContent === '03:00'));
    open({});
    const buttons = popup.panel.children.at(-1).children;
    assert.equal(buttons[1].disabled, true);
    await buttons[0].onclick();
    await open(null);
    assert.equal(requests[1].get('recent'), '1440');
    assert.equal(requests[2].get('recent'), '1440');
});

test('station input arrows follow playback independently of live observations', () => {
    const {MercatorCoordinate} = require('../../src/gui/map/maplibre/maplibre-gl.js');
    const controls = {}, paint = {};
    let click, data, panel;
    const document = {
        getElementById(id) { return controls[id] ??= {value: '100', checked: false, nextElementSibling: {}}; },
        createElement() { return {children: [], append(...children) { this.children.push(...children); }}; }
    };
    class Popup {
        remove() { panel = null; }
        setLngLat() { return this; }
        setDOMContent(node) { panel = node.children; return this; }
        addTo() {}
    }
    const map = {
        addSource() {}, getLayer() {}, getZoom: () => 10,
        addLayer(layer) { paint[layer.id] = layer.paint['line-color']; },
        setPaintProperty(id, key, value) { paint[id + key] = value; },
        getSource() { return {setData(d) { data = d.features; }}; },
        on(type, layer, callback) { if (type === 'click') click = callback; }
    };
    const page = viewer(['stationHistory', 'windLegend', 'windPreview'], {document, maplibregl: {MercatorCoordinate, Popup}});
    let changeZone;
    const bridge = {timeZoneId: 'America/Denver', timeZoneChanged: {connect(fn) { changeZone = fn; }}};
    const setInputs = page.setupStationInputs(map, bridge);
    const rows = [{high: 10, color: '#123456'}, {high: 15, color: '#abcdef'}];
    const load = inputs => setInputs(inputs, {rows});
    assert.equal(paint['station-input-halo'], '#ffda24');
    assert.deepEqual(Array.from(paint['station-input-arrows']), ['get', 'color']);
    const station = {id: 'Ridge', lon: -111, lat: 45, speed: 10, direction: 270,
        heightMeters: 6.1, temperatureC: -4, cloudPercent: 20};
    const inputs = {stations: [station], unit: 'mph', time: '2025-05-20T20:00:00Z'};
    setInputs(inputs, {rows}, true);
    assert.equal(controls.stationInputResults.hidden, false);
    assert.equal(controls.stationInputs.checked, true);
    assert.equal(data.length, 1);
    controls.stationInputs.checked = false;
    controls.stationInputs.onchange();
    load(inputs);
    assert.equal(data.length, 0);
    load(null);
    assert.equal(controls.stationInputResults.hidden, true);
    load(inputs);
    assert.equal(controls.stationInputs.checked, false);
    assert.equal(data.length, 0);
    setInputs(inputs, {rows}, true);
    assert.equal(controls.stationInputs.checked, true);
    const tip = () => data[0].geometry.coordinates[1];
    assert.equal(data[0].properties.color, rows[0].color);
    const east = tip()[0] - station.lon;
    assert.ok(east > 0 && Math.abs(tip()[1] - station.lat) < 1e-8);
    controls.stationInputLength.value = '200';
    controls.stationInputLength.oninput();
    assert.ok(Math.abs(tip()[0] - station.lon - 2 * east) < 1e-8);
    controls.stationInputOpacity.value = '50';
    controls.stationInputOpacity.oninput();
    assert.equal(paint['station-input-arrowsline-opacity'], 0.5);
    click({features: data});
    assert.deepEqual(panel.map(node => node.textContent), ['Ridge', '2025-05-20 14:00 MDT', '(2025-05-20 20:00 UTC)', '10.0 mph · 270.0° from',
        'Measurement height 6.1 m AGL', 'Air temperature -4.0 °C', 'Cloud cover 20.0%']);
    bridge.timeZoneId = 'UTC';
    changeZone();
    assert.equal(panel[1].textContent, '2025-05-20 20:00 UTC');
    assert.equal(panel[2].textContent, '');
    load({...inputs, stations: [{...station, speed: 18, direction: 0}]});
    assert.equal(data[0].properties.color, rows[1].color);
    assert.equal(panel, null);
    assert.ok(tip()[1] < station.lat);
    load({...inputs, stations: [{...station, speed: 0}]});
    const square = data[0].geometry.coordinates;
    assert.deepEqual(square[0], square.at(-1));
    load(null);
    assert.equal(data.length, 0);
    assert.equal(controls.stationInputResults.hidden, true);
    assert.equal(controls.stations, undefined);
});

test('station timestamps distinguish repeated hours and fall back to UTC for unknown zones', () => {
    const {stationClock} = viewer(['stationHistory']);
    const clock = stationClock('America/Denver');
    const first = Date.parse('2025-11-02T07:00Z');
    assert.equal(clock.stamp(first), '2025-11-02 01:00 MDT (2025-11-02 07:00 UTC)');
    assert.equal(clock.stamp(first + 3600000), '2025-11-02 01:00 MST (2025-11-02 08:00 UTC)');
    assert.equal(stationClock('Invalid/Zone').stamp(first), '2025-11-02 07:00 UTC');
});

test('180 days of minute observations render with bounded SVG size and exact extremes', () => {
    const document = {createElementNS() {
        return {children: [], appendChild(child) { this.children.push(child); },
            setAttribute(name, value) { this[name] = value; }};
    }};
    const page = viewer(['stationHistory'], {document});
    const points = Array.from({length: 180 * 24 * 60}, (_, i) => ({time: i * 60000, value: 5}));
    points[123].value = -25;
    points[124].value = 35;
    const end = points.at(-1).time;
    const chart = page.stationScatter({key: 'air_temp', label: 'Temperature', unit: '°C'},
        points, 0, end, true, page.stationClock('UTC'));
    const dots = chart.children.filter(child => child.cx !== undefined);
    assert.ok(dots.length <= 4 * 152);
    assert.equal(dots[0].cx, 32);
    assert.equal(dots.at(-1).cx, 184);
    assert.ok(dots.some(dot => dot.children[0].textContent.includes('02:03 UTC · -25 °C')));
    assert.ok(dots.some(dot => dot.children[0].textContent.includes('02:04 UTC · 35 °C')));
    assert.ok(chart.children.some(child => child.textContent === -26));
    assert.ok(chart.children.some(child => child.textContent === 35));
});
