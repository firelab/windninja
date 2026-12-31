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
    const runs = page.createRunPicker((run, preserveView) => loads.push([run.label, preserveView]));
    runs.replace([{label: 'First'}, {label: 'Second'}, {label: 'Last'}]);
    return {runs, ui, timer, loads};
}

test('start with the first run and advance only when rendering has finished', async () => {
    const {runs, ui, timer, loads} = picker();
    assert.deepEqual(loads, [['First', false]]);
    ui.repeatRuns.onclick();
    assert.equal(ui.repeatRuns['aria-pressed'], 'false');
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

test('playback loops by default, opening the chooser pauses, and replacing runs cancels pending frames', async () => {
    const {runs, ui, timer, loads} = picker();
    runs.finish();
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
    assert.equal(ui.runBar.hidden, false);
    runs.finish();
    assert.equal(ui.run.disabled, true);
    assert.equal(ui.runName.textContent, 'New run');
    runs.reset();
    assert.equal(ui.runBar.hidden, true);
    runs.replace([{label: 'Failed run'}]);
    runs.reset();
    assert.equal(ui.runBar.hidden, true);
    runs.replace([]);
    assert.equal(ui.runBar.hidden, true);
});

test('only opening a batch fits the map to the wind field', () => {
    const {runs, ui, loads} = picker();
    runs.finish();
    ui.nextRun.onclick();
    runs.finish();
    ui.previousRun.onclick();
    runs.finish();
    ui.runList.children[2].onclick();
    runs.finish();
    ui.playRuns.onclick();
    assert.deepEqual(loads, [
        ['First', false], ['Second', true], ['First', true], ['Last', true], ['First', true]
    ]);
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
    const tracer = {
        setField(field) {
            this.field = field;
            return Boolean(field);
        }
    };
    const setModel = page.setupModelWinds(map, {remove() {}}, tracer);
    const paired = {modelUrl: 'model.fgbz'};
    const legend = {rows: [{high: 10, color: '#00ff00'}]};
    setModel({}, legend);
    assert.ok(ui.modelResults.hidden);
    setModel(paired, legend);
    assert.equal(ui.modelResults.hidden, false);
    setModel({name: 'ridge_point_100m.fgbz'}, legend);
    assert.ok(ui.modelResults.hidden);
    assert.ok(ui.model.disabled && ui.modelRaster.disabled);
    setModel(paired, legend);
    assert.equal(ui.modelResults.hidden, false);
    assert.ok(!ui.model.disabled && !ui.modelRaster.disabled);
    page.readRunArchive = async url => url;
    page.readWindFile = async url => ({field: {
        url, features: [{properties: {speed: 5}}], vectorData() {}
    }});
    ui.modelParticles.checked = true;
    await ui.modelParticles.onchange();
    assert.equal(tracer.field.url, paired.modelUrl);
    assert.equal(tracer.field.features[0].properties.color, '#00ff00');
    assert.ok(!ui.model.checked && !ui.modelRaster.checked);
    assert.equal(ui.modelParticlesOptions.disabled, false);
    assert.equal(ui.modelFlowStatus.textContent, '');
    ui.modelParticleThickness.value = '175';
    ui.modelParticleThickness.oninput();
    assert.equal(tracer.thickness, 1.75);
    await setModel({modelUrl: 'next.fgbz'}, legend);
    assert.equal(tracer.field.url, 'next.fgbz');
    setModel(paired, {recorded: true, rows: legend.rows});
    assert.equal(tracer.field, undefined);
    assert.ok(ui.modelParticles.disabled);
    await setModel(paired, legend);
    assert.equal(tracer.field.url, paired.modelUrl);
    ui.modelParticles.checked = false;
    await ui.modelParticles.onchange();
    assert.equal(tracer.field, undefined);
    assert.ok(ui.modelParticlesOptions.disabled);
    setModel(null);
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

test('same-time point runs stay distinguishable when changing time zones', () => {
    const {runs, ui} = picker();
    const label = 'Point\n2025-05-20 14:00 MDT';
    runs.replace([{label, name: 'north.fgbz'}, {label, name: 'south.fgbz'}]);
    assert.equal(ui.runName.textContent, label + '\nnorth');
    assert.equal(ui.runList.children[1].textContent, label + '\nsouth');
    ui.runList.children[1].onclick();
    runs.relabel(['Point\n20:00 UTC', 'Point\n20:00 UTC']);
    assert.equal(ui.runName.textContent, 'Point\n20:00 UTC\nsouth');
    assert.equal(ui.run.title, ui.runName.textContent);
    runs.replace(['a', 'b'].map(folder => ({label, name: 'ridge.fgbz', url: 'file:///' + folder + '/ridge.fgbz'})));
    assert.match(ui.runName.textContent, /a\/ridge/);
    assert.match(ui.runList.children[1].textContent, /b\/ridge/);
});

test('speed rasters avoid square power-of-two canvas textures without blending cells', () => {
    const document = {
        createElement() {
            return {
                getContext() { return this; },
                putImageData(image) { this.image = image; },
                drawImage(...args) { this.draw = args; }
            };
        }
    };
    class ImageData {
        constructor(data) { this.data = data; }
    }
    const {speedRasterCanvas} = viewer(['windPreview'], {document, ImageData});
    const pixels = new Uint8ClampedArray(4 * 4 * 4);
    const canvas = speedRasterCanvas(4, 4, pixels);
    assert.equal(canvas.width, 8);
    assert.equal(canvas.height, 4);
    assert.equal(canvas.imageSmoothingEnabled, false);
    assert.equal(canvas.draw[0].image.data, pixels);
    assert.deepEqual(canvas.draw.slice(1), [0, 0, 8, 4]);
    for (const [width, height] of [[3, 3], [4, 8], [66, 61]]) {
        const data = new Uint8ClampedArray(width * height * 4);
        assert.equal(speedRasterCanvas(width, height, data).image.data, data);
    }
});
