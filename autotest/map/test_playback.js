const test = require('node:test');
const assert = require('node:assert/strict');
const {viewer, clock} = require('./viewer');

function picker() {
    const timer = clock();
    function button() {
        return {
            children: [], addEventListener() {}, focus() {},
            appendChild(node) { this.children.push(node); },
            replaceChildren() { this.children = []; },
            setAttribute(name, value) { this[name] = value; },
            removeAttribute(name) { delete this[name]; }
        };
    }
    const ui = {};
    const document = {addEventListener() {}, createElement: button, getElementById(id) { return ui[id] ??= button(); }};
    const page = viewer(['windPreview'], {document, ...timer});
    const loads = [];
    const runs = page.createRunPicker((run, playback) => loads.push([run.label, playback]));
    runs.replace([{label: 'First'}, {label: 'Second'}, {label: 'Last'}]);
    return {runs, ui, timer, loads};
}

test('start with the first run and advance only when rendering has finished', async () => {
    const {runs, ui, timer, loads} = picker();
    assert.deepEqual(loads, [['First', false]]);
    ui.playRuns.onclick();
    assert.equal(timer.size, 0);
    runs.finish();
    await timer.tick();
    assert.equal(ui.runName.textContent, 'Second');
    await timer.tick();
    assert.equal(loads.length, 2);
    runs.finish();
    await timer.tick();
    runs.finish();
    assert.deepEqual(loads, [['First', false], ['Second', true], ['Last', true]]);
    assert.equal(ui.playRuns['aria-pressed'], 'false');
    assert.equal(timer.size, 0);
});

test('repeat wraps, opening the chooser pauses, and replacing runs cancels pending frames', async () => {
    const {runs, ui, timer, loads} = picker();
    runs.finish();
    ui.repeatRuns.onclick();
    ui.playRuns.onclick();
    for (let i = 0; i < 3; ++i) {
        await timer.tick();
        runs.finish();
    }
    assert.deepEqual(loads.at(-1), ['First', true]);
    ui.run.onclick();
    assert.equal(ui.runList.hidden, false);
    assert.equal(timer.size, 0);
    ui.runList.children[1].onclick();
    runs.relabel(['A', 'B', 'C']);
    assert.equal(ui.runName.textContent, 'B');
    assert.equal(ui.run.disabled, true);
    runs.finish();
    ui.playRuns.onclick();
    assert.equal(timer.size, 1);
    runs.replace([{label: 'New run'}]);
    await timer.tick();
    assert.deepEqual(loads.at(-1), ['New run', false]);
    assert.equal(ui.runBar.hidden, true);
});

test('weather model controls follow the selected run and hide on clear or load failure', async () => {
    const ui = {};
    const document = {getElementById(id) {
        return ui[id] ??= {id, checked: false, value: '100', nextElementSibling: {}};
    }};
    const page = viewer(['windPreview', 'windLegend'], {document});
    const map = {
        addSource() {}, addLayer() {}, on() {}, setPaintProperty() {}, setLayoutProperty() {},
        getLayer() {}, getSource() { return {setData() {}}; }
    };
    const setModel = page.setupModelWinds(map, {remove() {}});
    const paired = {modelUrl: 'model.fgbz'};
    const legend = {rows: [{high: 10}]};
    setModel({}, legend);
    assert.ok(ui.modelResults.hidden);
    setModel(paired, legend);
    assert.equal(ui.modelResults.hidden, false);
    setModel(paired, {recorded: true, rows: legend.rows});
    assert.ok(ui.modelResults.hidden);
    page.readRunArchive = async () => { throw new Error('Missing archive'); };
    setModel(paired, legend);
    ui.model.checked = true;
    await ui.model.onchange();
    assert.ok(ui.modelResults.hidden);
    assert.match(ui.modelStatus.textContent, /Missing archive/);
    setModel(null);
    assert.ok(ui.modelResults.hidden);
    assert.equal(ui.modelStatus.textContent, '');
});
