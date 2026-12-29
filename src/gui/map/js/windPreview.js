'use strict';

// Qt WebEngine 6.2 lacks the abort check MapLibre uses after fetching tiles.
function installAbortCheck() {
    if (typeof AbortSignal.prototype.throwIfAborted === 'function') return;
    Object.defineProperty(AbortSignal.prototype, 'throwIfAborted', {
        configurable: true,
        writable: true,
        value() {
            if (!this.aborted) return;
            if ('reason' in this) throw this.reason;
            throw new DOMException('The operation was aborted.', 'AbortError');
        }
    });
}

if (typeof AbortSignal.prototype.throwIfAborted !== 'function') {
    installAbortCheck();
    // Vector tile workers have their own AbortSignal prototype.
    const workerUrl = maplibregl.getWorkerUrl();
    const bootstrap = `(${installAbortCheck})(); importScripts(${JSON.stringify(workerUrl)});`;
    maplibregl.setWorkerUrl(URL.createObjectURL(new Blob([bootstrap], {type: 'text/javascript'})));
}

const element = id => document.getElementById(id);

function statusText(text, error = false) {
    element('message').textContent = text;
    element('message').classList.toggle('error', error);
}

async function readWindFile(file, showProgress = true) {
    const zip = await JSZip.loadAsync(file);
    const entries = zip.file(/\.fgb$/i);
    if (entries.length !== 1) throw new Error('Select a WindNinja archive containing one .fgb file.');
    const data = await entries[0].async('uint8array');
    const field = new WindField();
    for await (const feature of flatgeobuf.deserialize(data)) {
        field.add(feature);
        if (field.count % 8192 === 0) {
            if (showProgress) statusText('Reading ' + field.count.toLocaleString() + ' cells…');
            await new Promise(resolve => setTimeout(resolve, 0));
        }
    }
    if (!field.count) throw new Error('This archive contains no wind vectors.');
    return {field, legend: showProgress ? await readLegend(zip, field) : null};
}

function reportBasemapError(source, error) {
    // MapLibre includes the full tile URL in some errors. Keep tokens out of logs.
    const detail = String(error?.message || error || 'Unknown error')
        .replace(/([?&]access_token=)[^&\s"']+/gi, '$1[redacted]');
    const status = error?.status ? 'HTTP ' + error.status + ' ' : '';
    const message = 'Basemap ' + source + ': ' + status + detail;
    console.error(message);
    element('tileError').textContent = message.split('https://')[0].slice(0, 160);
}

// Qt reports status 0 for file URLs.
function readRunArchive(url) {
    return new Promise((resolve, reject) => {
        const xhr = new XMLHttpRequest();
        xhr.open('GET', url);
        xhr.responseType = 'arraybuffer';
        xhr.onload = () => {
            if ((xhr.status === 0 || xhr.status === 200) && xhr.response?.byteLength) {
                resolve(xhr.response);
            } else {
                reject(new Error('Missing or empty simulation archive.'));
            }
        };
        xhr.onerror = () => reject(new Error('Cannot read simulation archive.'));
        xhr.send();
    });
}

// Keep the chooser inside the map page. A single-line HTML select opens a
// separate Qt WebEngine popup on WSL, even before a timestep is chosen.
function createRunPicker(load) {
    const bar = element('runBar');
    const button = element('run');
    const list = element('runList');
    const previous = element('previousRun');
    const next = element('nextRun');
    const play = element('playRuns');
    const repeat = element('repeatRuns');
    let playing = false;
    let looping = false;
    let timer;
    let runs = [];
    let index = -1;

    function close() {
        list.hidden = true;
        button.setAttribute('aria-expanded', 'false');
    }

    function update(loading) {
        previous.disabled = loading || index <= 0;
        next.disabled = loading || index < 0 || index === runs.length - 1;
        button.disabled = loading;
        const label = list.children[index]?.textContent || 'Select a timestep';
        element('runName').textContent = label;
        button.title = label;
        button.setAttribute('aria-label', 'Simulation run · ' + label);
    }

    function setPlaying(active) {
        clearTimeout(timer);
        playing = active;
        play.setAttribute('aria-pressed', String(active));
        play.title = active ? 'Pause playback' : 'Play timesteps';
        play.setAttribute('aria-label', play.title);
    }

    // Start the delay only after this frame is ready. Never queue loads on a
    // fixed interval: large grids can take longer than the frame duration.
    function schedule() {
        if (!playing || button.disabled) return;
        if (!looping && index === runs.length - 1) {
            setPlaying(false);
            return;
        }
        clearTimeout(timer);
        timer = setTimeout(() => select((index + 1) % runs.length, true), 1000);
    }

    function select(i, playback = false) {
        if (i < 0 || i >= runs.length) return;
        if (!playback) setPlaying(false);
        close();
        list.children[index]?.removeAttribute('aria-current');
        index = i;
        list.children[index].setAttribute('aria-current', 'true');
        update(true);
        load(runs[index], playback);
    }

    function reset() {
        setPlaying(false);
        close();
        list.children[index]?.removeAttribute('aria-current');
        index = -1;
        update(false);
    }

    play.onclick = () => {
        close();
        setPlaying(!playing);
        if (!playing || button.disabled) return;
        if (index < 0 || index === runs.length - 1) select(0, true);
        else schedule();
    };
    repeat.onclick = () => {
        looping = !looping;
        repeat.setAttribute('aria-pressed', String(looping));
        if (playing && !looping && index === runs.length - 1) setPlaying(false);
    };
    button.onclick = () => {
        setPlaying(false);
        if (!list.hidden) return close();
        list.hidden = false;
        button.setAttribute('aria-expanded', 'true');
        list.children[Math.max(index, 0)]?.focus();
    };
    previous.onclick = () => select(index - 1);
    next.onclick = () => select(index + 1);
    list.onkeydown = event => {
        const active = event.target;
        const target = {
            ArrowUp: active.previousElementSibling,
            ArrowDown: active.nextElementSibling,
            Home: list.firstElementChild,
            End: list.lastElementChild,
            Escape: button
        }[event.key];
        if (!target) return;
        event.preventDefault();
        if (target === button) close();
        target.focus();
    };
    document.addEventListener('pointerdown', event => {
        if (!bar.contains(event.target)) close();
    });
    bar.addEventListener('focusout', event => {
        if (!bar.contains(event.relatedTarget)) close();
    });

    function replace(batch) {
        reset();
        runs = batch;
        bar.hidden = runs.length < 2;
        list.replaceChildren();
        runs.forEach((run, i) => {
            const option = document.createElement('button');
            option.textContent = run.label;
            option.onclick = () => select(i);
            list.appendChild(option);
        });
        if (runs.length) select(0);
    }

    function relabel(labels) {
        if (labels.length !== runs.length) return;
        labels.forEach((label, i) => { list.children[i].textContent = label; });
        update(button.disabled);
    }

    function finish() {
        update(false);
        schedule();
    }

    return {replace, reset, relabel, finish};
}

function terrainPitch(enabled) {
    return enabled ? 55 : 0;
}

function restoreMapPreferences(map, bridge) {
    let pendingPitch;
    const saved = bridge.preferences || {};
    const values = {};
    function save(changes) {
        Object.assign(values, changes);
        bridge.savePreferences(values);
    }

    // Track explicit choices separately from controls temporarily forced by a run or station selection.
    for (const id of ['basemap', 'boundary', 'showDem', 'demOpacity', 'terrain', 'scale',
        'fire-active', 'fire-recent', 'fire-modis', 'fire-viirs', 'stations', 'vectors',
        'windOpacity', 'windThickness', 'spacing', 'particles', 'showLegend', 'model']) {
        const control = element(id);
        const value = saved[id];
        const checkbox = control.type === 'checkbox';
        const range = control.type === 'range';
        if (checkbox) {
            if (typeof value === 'boolean') control.checked = value;
        } else if (range) {
            if (Number.isFinite(value) && value >= Number(control.min) && value <= Number(control.max))
                control.value = value;
        } else if (Array.from(control.options).some(option => option.value === value)) {
            control.value = value;
        }
        const read = () => checkbox ? control.checked : range ? Number(control.value) : control.value;
        values[id] = read();
        control.addEventListener(range ? 'input' : 'change', () => {
            if (id === 'terrain') {
                pendingPitch = terrainPitch(control.checked);
                save({terrain: control.checked, pitch: pendingPitch});
            } else {
                save({[id]: read()});
            }
        });
    }

    if (typeof saved.expanded === 'boolean') {
        values.expanded = saved.expanded;
        expandLayers(saved.expanded);
    }
    element('layersToggle').addEventListener('click', () => save({expanded: !element('layerBody').hidden}));

    const {lng, lat, zoom, pitch, bearing} = saved;
    if ([lng, lat, zoom, pitch, bearing].every(Number.isFinite) &&
        Math.abs(lng) <= 180 && Math.abs(lat) <= 85.051129 && zoom >= 0 && zoom <= 21 &&
        pitch >= 0 && pitch <= 75 && Math.abs(bearing) <= 180) {
        map.jumpTo({center: [lng, lat], zoom, pitch, bearing});
    }
    function camera() {
        const {lng, lat} = map.getCenter();
        return {lng, lat, zoom: map.getZoom(), pitch: map.getPitch(), bearing: map.getBearing()};
    }
    Object.assign(values, camera());
    map.on('moveend', () => {
        pendingPitch = undefined;
        save(camera());
    });
    return () => {
        const view = camera();
        if (pendingPitch !== undefined) view.pitch = pendingPitch;
        return {...values, ...view};
    };
}

function connectMap(picker, clearWind, map, initialize) {
    if (!window.qt?.webChannelTransport) return initialize();
    new QWebChannel(qt.webChannelTransport, channel => {
        const bridge = channel.objects.bridge;
        function applyTheme() {
            document.documentElement.classList.toggle('dark', bridge.darkMode);
            map.setPaintProperty('paper', 'background-color', bridge.darkMode ? '#15212a' : '#e2e9ec');
            map.fire('themechange');
        }
        bridge.darkModeChanged.connect(applyTheme);
        applyTheme();
        bridge.runLabelsChanged.connect(picker.relabel);
        bridge.runsAvailable.connect(runs => {
            picker.replace(runs);
            if (!runs.length) clearWind();
        });
        initialize(bridge);
        setupMapInputs(map, bridge);
        bridge.ready();
    });
}

function setupBasemaps(map) {
    const selector = element('basemap');
    const layers = [];
    let forestStyle;
    let revision = 0;

    function addLayer(layer) {
        map.addLayer(layer, map.getLayer('dem-image') ? 'dem-image' : 'wind-halo');
        layers.push(layer.id);
    }

    function raster(name, tileSize, maxzoom, attribution, opacity = 1) {
        addLayer({
            id: name, type: 'raster',
            source: {type: 'raster', tiles: [basemapUrls[name]], tileSize, maxzoom, attribution},
            paint: {'raster-opacity': opacity}
        });
    }

    async function select() {
        const current = ++revision;
        const name = selector.value;
        element('tileError').textContent = '';
        for (const id of layers) map.removeLayer(id);
        layers.length = 0;
        for (const id of Object.keys(basemapUrls)) {
            if (map.getSource(id)) map.removeSource(id);
        }

        if (name === 'none') return;
        if (name === 'usgs') {
            raster(name, 256, 16, 'USGS The National Map');
        } else if (name === 'forest') {
            // ArcGIS publishes relative resource paths and a service URL instead of TileJSON.
            if (!forestStyle) {
                const response = await fetch(basemapUrls.forest + '/resources/styles/root.json');
                if (!response.ok) throw new Error('HTTP ' + response.status + ' ' + response.statusText);
                const style = await response.json();
                if (current !== revision) return;
                map.setGlyphs(basemapUrls.forest + '/resources/fonts/{fontstack}/{range}.pbf');
                map.setSprite(basemapUrls.forest + '/resources/sprites/sprite');
                forestStyle = style;
            }
            const {bounds, attribution, minzoom, maxzoom} = forestStyle.sources.esri;
            map.addSource(name, {
                type: 'vector', bounds, attribution, minzoom, maxzoom,
                tiles: [basemapUrls.forest + '/tile/{z}/{y}/{x}.pbf']
            });
            for (const layer of forestStyle.layers) {
                addLayer({...layer, source: name});
            }
            raster('hillshade', 256, 16, 'Esri', 0.35);
        } else {
            raster(name, 512, 17, '© <a href="https://www.mapbox.com/about/maps/">Mapbox</a> ' +
                '© <a href="https://www.openstreetmap.org/copyright">OpenStreetMap</a>');
        }
    }

    selector.disabled = false;
    selector.onchange = () => {
        const name = selector.value;
        const pending = select();
        const request = revision;
        pending.catch(error => {
            if (revision === request) reportBasemapError(name, error);
        });
    };
    selector.onchange();
}

function expandLayers(expanded) {
    element('layerBody').hidden = !expanded;
    element('layersToggle').setAttribute('aria-expanded', String(expanded));
}

function mapPadding(margin) {
    const width = element('layers').offsetWidth;
    const reserve = !element('layerBody').hidden && element('map').clientWidth > width + 260;
    const bottom = element('runBar').hidden ? margin : element('runBar').offsetHeight + 42;
    return {top: margin, bottom, left: margin, right: margin + (reserve ? width : 0)};
}

// Only read the paired initialization archive on demand. Keep its source
// available across visibility changes, but discard it when the run changes.
function setupModelWinds(map, popup, widths) {
    const toggle = element('model');
    const status = element('modelStatus');
    const empty = {type: 'FeatureCollection', features: []};
    let current;
    map.addSource('model-wind', {type: 'geojson', tolerance: 0, data: empty});
    map.addLayer({id: 'model-arrows', type: 'line', source: 'model-wind',
        layout: {visibility: 'none', 'line-cap': 'round', 'line-join': 'round'},
        paint: {'line-color': ['get', 'color'], 'line-width': widths['model-arrows']}});
    map.on('click', 'model-arrows', event => {
        const p = event.features[0].properties;
        popup.setLngLat(event.lngLat).setText('Weather model · ' + p.speed.toFixed(1) + ' ' + current.units +
            ' · ' + (p.calm ? 'Calm' : p.dir + '° from')).addTo(map);
    });

    function update() {
        const visible = toggle.checked && !toggle.disabled;
        map.setLayoutProperty('model-arrows', 'visibility', visible ? 'visible' : 'none');
        if (!visible) {
            status.textContent = '';
            return;
        }
        status.textContent = current.loaded ? current.note : 'Loading model winds…';
        if (current.loaded || current.loading) return;
        const run = current;
        run.loading = true;
        return readRunArchive(run.url).then(data => readWindFile(data, false)).then(async ({field}) => {
            if (run !== current) return;
            const aboveScale = applyWindScale(field.features, run.rows);
            run.note = aboveScale ? 'Speeds above the legend maximum use the highest color.' : '';
            await map.getSource('model-wind').setData({type: 'FeatureCollection', features: field.features}, true);
            if (run !== current) return;
            run.loaded = true;
            update();
        }).catch(error => {
            if (run !== current) return;
            run.loading = false;
            if (toggle.checked) {
                toggle.checked = false;
                update();
                status.textContent = 'Model winds unavailable. ' + error.message;
            }
        });
    }
    let preferred = toggle.checked;
    toggle.onchange = () => {
        preferred = toggle.checked;
        popup.remove();
        update();
    };
    return (file, legend) => {
        const rows = legend?.recorded ? null : legend?.rows;
        current = {url: file?.modelUrl, units: legend?.unit || speedUnit(file?.units), rows};
        toggle.disabled = !current.url || !rows?.length;
        toggle.parentElement.title = !current.url ? 'Requires weather model output for this run' :
            toggle.disabled ? 'Wind speed class thresholds unavailable for this run' : '';
        toggle.checked = !toggle.disabled && preferred;
        map.getSource('model-wind').setData(empty);
        return update();
    };
}

function vectorWidths(scale) {
    // Scale both zoom stops so MapLibre can still interpolate as the user zooms.
    const width = (low, high) => ['interpolate', ['linear'], ['zoom'], 11, low * scale, 16, high * scale];
    return {
        'wind-halo': width(1.1, 3),
        arrows: width(0.7, 1.7),
        'model-arrows': 2.5 * scale
    };
}

function startMap() {
    const layers = element('layersToggle');
    layers.onclick = () => expandLayers(element('layerBody').hidden);
    expandLayers(element('map').clientWidth >= 540);
    const map = new maplibregl.Map({
        container: 'map', center: [-110, 45], zoom: 4, maxZoom: 21,
        renderWorldCopies: false, maxPitch: 75,
        style: {
            version: 8, sources: {},
            layers: [{id: 'paper', type: 'background', paint: {'background-color': '#e2e9ec'}}]
        }
    });
    map.addControl(new maplibregl.NavigationControl({visualizePitch: true}), 'top-left');
    const extents = element('extents');
    map.addControl({onAdd: () => extents, onRemove: () => extents.remove()}, 'top-left');
    new ResizeObserver(() => map.resize()).observe(element('map'));
    const popup = new maplibregl.Popup();
    const tracer = new WindTracer(element('flow'), map);
    let field, filename, units, setModel;
    const vectors = element('vectors');
    const opacity = element('windOpacity');
    const thickness = element('windThickness');
    const spacing = element('spacing');
    const showLegend = element('showLegend');
    const legend = element('legend');
    let currentLegend;
    map.on('themechange', () => {
        if (currentLegend?.rows.length) updateSpeedKey(currentLegend, units);
    });

    function updateVectors() {
        const visible = vectors.checked;
        thickness.disabled = !field;
        opacity.disabled = spacing.disabled = !field || !visible;
        for (const id of ['wind-halo', 'arrows'])
            map.setLayoutProperty(id, 'visibility', visible ? 'visible' : 'none');
        if (!visible) popup.remove();
    }
    vectors.onchange = updateVectors;
    opacity.oninput = () => {
        element('windPercent').textContent = opacity.value + '%';
        for (const id of ['wind-halo', 'arrows'])
            map.setPaintProperty(id, 'line-opacity', Number(opacity.value) / 100);
    };
    showLegend.onchange = () => {
        legend.hidden = !showLegend.checked || showLegend.disabled;
    };
    const picker = createRunPicker(load);
    let loadRevision = 0;

    function updateFlow() {
        const enabled = field && element('particles').checked;
        const active = tracer.setField(enabled ? field : null);
        element('flowStatus').textContent = !enabled ? '' : active
            ? 'Relative particle speed' : 'No moving wind on a complete grid patch';
    }
    element('particles').onchange = updateFlow;

    function clearWind() {
        ++loadRevision;
        field = filename = undefined;
        popup.remove();
        map.getSource('wind').setData({type: 'FeatureCollection', features: []});
        picker.reset();
        element('particles').disabled = true;
        map.fire('windbounds', {bounds: null});
        element('counts').textContent = '';
        vectors.disabled = showLegend.disabled = element('clearWind').disabled = true;
        updateVectors();
        setModel(null);
        currentLegend = null;
        displayLegend(null);
        legend.hidden = true;
        updateFlow();
        statusText('');
    }

    async function load(file, playback) {
        if (!file) return;
        const revision = ++loadRevision;
        statusText('Reading ' + file.name + '…');
        try {
            const archive = await readRunArchive(file.url);
            const next = await readWindFile(archive);
            if (revision !== loadRevision) return;
            popup.remove();
            // MapLibre's second argument requests completion of the worker update.
            const windReady = map.getSource('wind').setData({type: 'FeatureCollection', features: next.field.features}, true);
            field = next.field;
            element('particles').disabled = false;
            updateFlow();
            filename = file.name;
            units = next.legend.unit || speedUnit(file.units);
            element('counts').textContent = next.field.count.toLocaleString() + ' cells';
            vectors.disabled = element('clearWind').disabled = false;
            updateVectors();
            const modelReady = setModel(file, next.legend);
            currentLegend = next.legend;
            showLegend.disabled = !displayLegend(currentLegend, units);
            showLegend.onchange();
            map.fire('windbounds', {bounds: field.bounds, preserveView: playback});
            await Promise.all([windReady, modelReady]);
            if (revision !== loadRevision) return;
            await new Promise(resolve => {
                map.once('render', resolve);
                map.triggerRepaint();
            });
            if (revision !== loadRevision) return;
            statusText(filename + ' · Click a symbol to inspect exported values');
        } catch (error) {
            if (revision !== loadRevision) return;
            picker.reset();
            statusText('Cannot load ' + file.name + '. ' + error.message +
                (filename ? ' Still showing ' + filename : ''), true);
        } finally {
            if (revision === loadRevision) {
                picker.finish();
            }
        }
    }

    map.on('error', event => {
        if (event.sourceId === 'elevation') {
            if (map.getTerrain()) element('terrainError').textContent = 'Elevation tiles unavailable.';
        } else if (event.sourceId && Object.prototype.hasOwnProperty.call(basemapUrls, event.sourceId)) {
            reportBasemapError(event.sourceId, event.error);
        } else {
            console.error('MapLibre: ' + String(event.error.message).split('?')[0]);
            statusText(event.error.message, true);
        }
    });
    map.on('load', () => {
        map.addSource('elevation', {
            type: 'raster-dem', encoding: 'terrarium', tileSize: 256, maxzoom: 14,
            tiles: ['https://s3.amazonaws.com/elevation-tiles-prod/terrarium/{z}/{x}/{y}.png'],
            attribution: 'Mapzen elevation tiles'
        });
        const terrain = element('terrain');
        const scale = element('scale');
        function updateTerrain() {
            element('factor').value = Number(scale.value).toFixed(1) + '×';
            map.setTerrain(terrain.checked ? {source: 'elevation', exaggeration: Number(scale.value)} : null);
            tracer.restart();
        }
        scale.oninput = updateTerrain;
        terrain.disabled = false;
        terrain.onchange = () => {
            element('terrainError').textContent = '';
            element('relief').hidden = !terrain.checked;
            updateTerrain();
            map.easeTo({pitch: terrainPitch(terrain.checked), duration: 450});
        };
        map.addSource('wind', {
            type: 'geojson', tolerance: 0, data: {type: 'FeatureCollection', features: []}
        });
        const widths = vectorWidths(Number(thickness.value) / 100);
        for (const [id, color] of [
            ['wind-halo', '#ffffff'],
            ['arrows', ['get', 'color']]
        ]) {
            map.addLayer({
                id, type: 'line', source: 'wind',
                layout: {'line-cap': 'round', 'line-join': 'round'},
                paint: {'line-color': color, 'line-width': widths[id], 'line-opacity': 0.94}
            });
        }
        map.on('click', 'wind-halo', event => {
            const {properties} = event.features[0];
            const direction = properties.calm ? 'Calm' : properties.dir + '° from';
            popup.setLngLat(event.lngLat)
                .setText('Speed ' + properties.speed.toFixed(1) + ' ' + (units || 'output units') + ' · ' + direction)
                .addTo(map);
        });

        thickness.oninput = () => {
            element('thicknessPercent').textContent = thickness.value + '%';
            const scaled = vectorWidths(Number(thickness.value) / 100);
            for (const [id, width] of Object.entries(scaled))
                map.setPaintProperty(id, 'line-width', width);
        };
        spacing.onchange = event => {
            const stride = Number(event.target.value);
            for (const id of ['wind-halo', 'arrows']) {
                map.setFilter(id, ['>=', ['get', 'stride'], stride]);
            }
        };
        element('clearWind').onclick = clearWind;
        connectMap(picker, clearWind, map, bridge => {
            if (bridge) window.mapPreferenceSnapshot = restoreMapPreferences(map, bridge);
            element('relief').hidden = !terrain.checked;
            updateTerrain();
            setModel = setupModelWinds(map, popup, widths);
            opacity.oninput();
            thickness.oninput();
            spacing.onchange({target: spacing});
            updateVectors();
            setupFireLayers(map, popup);
            setupBasemaps(map);
            statusText('');
        });
    });
}
