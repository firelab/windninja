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

async function readWindFile(file, {model = false, progress} = {}) {
    const zip = await JSZip.loadAsync(file);
    const entries = zip.file(/\.fgb$/i);
    if (entries.length !== 1) throw new Error('Select a WindNinja archive containing one .fgb file.');
    const data = await entries[0].async('uint8array');
    const field = new WindField();
    for await (const feature of flatgeobuf.deserialize(data)) {
        field.add(feature);
        if (field.count % 8192 === 0) {
            progress?.(field.count);
            await new Promise(resolve => setTimeout(resolve, 0));
        }
    }
    if (!field.count) throw new Error('This archive contains no wind vectors.');
    return {field, legend: model ? null : await readLegend(zip, field),
        inputs: model ? null : await readStationInputs(zip)};
}

async function readStationInputs(zip) {
    const entries = zip.file(/_stations\.json$/i);
    if (entries.length !== 1) return null;
    try {
        const data = JSON.parse(await entries[0].async('string'));
        const unit = speedUnit(data.units);
        if (!unit || !Array.isArray(data.stations)) return null;
        const stations = data.stations.filter(s => typeof s?.id === 'string' &&
            [s.lon, s.lat, s.speed, s.direction, s.heightMeters, s.temperatureC, s.cloudPercent].every(Number.isFinite) &&
            Math.abs(s.lon) <= 180 && Math.abs(s.lat) <= 85.051129 && s.speed >= 0 &&
            s.direction >= 0 && s.direction <= 360);
        const time = typeof data.validTimeUtc === 'string' ? data.validTimeUtc : '';
        return stations.length ? {stations, unit, time} : null;
    } catch {
        // A damaged optional station entry must not prevent loading the wind field.
        return null;
    }
}

function stationInputFeature(station, zoom, scale) {
    const {lon, lat, direction, speed} = station;
    const origin = maplibregl.MercatorCoordinate.fromLngLat([lon, lat]);
    const pixel = scale / (512 * 2 ** zoom);
    // Geographic wind direction is the bearing FROM which the wind blows.
    const angle = direction * Math.PI / 180;
    const x = -Math.sin(angle), y = Math.cos(angle);
    function point(along, across) {
        const p = new maplibregl.MercatorCoordinate(origin.x + pixel * (along * x - across * y),
            origin.y + pixel * (along * y + across * x));
        return p.toLngLat().toArray();
    }
    const length = 24 + Math.min(36, 5 * Math.sqrt(speed));
    const tip = point(length, 0);
    const coordinates = speed === 0
        ? [point(-6, -6), point(6, -6), point(6, 6), point(-6, 6), point(-6, -6)]
        : [[lon, lat], tip, point(length - 9, 6), tip, point(length - 9, -6)];
    return {type: 'Feature', properties: station, geometry: {type: 'LineString', coordinates}};
}

function setupStationInputs(map, bridge) {
    const toggle = element('stationInputs');
    const popup = new maplibregl.Popup({offset: 8});
    const localTime = document.createElement('div');
    localTime.className = 'station-local-time';
    const utcTime = document.createElement('small');
    function updateTime() {
        const time = Date.parse(current?.time);
        const clock = stationClock(bridge?.timeZoneId);
        localTime.textContent = Number.isFinite(time) ? clock.local(time) : 'Time unavailable';
        utcTime.textContent = Number.isFinite(time) && clock.utc ? '(' + clock.utc(time) + ')' : '';
    }
    bridge?.timeZoneChanged.connect(updateTime);
    const layers = [
        {id: 'station-input-halo', color: '#ffda24', extraWidth: 5},
        {id: 'station-input-edge', color: '#423917', extraWidth: 1.5},
        {id: 'station-input-arrows', color: ['get', 'color'], extraWidth: 0}
    ];
    let current;
    const empty = {type: 'FeatureCollection', features: []};
    map.addSource('station-inputs', {type: 'geojson', tolerance: 0, data: empty});
    for (const {id, color} of layers) {
        map.addLayer({id, type: 'line', source: 'station-inputs',
            layout: {'line-cap': 'round', 'line-join': 'round'},
            paint: {'line-color': color}});
    }
    function draw() {
        const active = current && toggle.checked;
        element('stationInputsOptions').disabled = !active;
        const scale = Number(element('stationInputLength').value) / 100;
        const features = active ? current.stations.map(s => stationInputFeature(s, map.getZoom(), scale)) : [];
        if (active) applyWindScale(features, current.rows);
        return map.getSource('station-inputs').setData({type: 'FeatureCollection', features}, true);
    }
    bindPercent('stationInputOpacity', value => {
        for (const {id} of layers) map.setPaintProperty(id, 'line-opacity', value);
    });
    bindPercent('stationInputThickness', value => {
        for (const {id, extraWidth} of layers) map.setPaintProperty(id, 'line-width', 4 * value + extraWidth);
    });
    bindPercent('stationInputLength', draw);
    map.on('zoomend', () => { if (current && toggle.checked) draw(); });
    toggle.onchange = () => { popup.remove(); draw(); };
    map.on('click', layers[0].id, event => {
        if (!current || !toggle.checked) return;
        if (map.getLayer('stations') &&
            map.queryRenderedFeatures(event.point, {layers: ['stations', 'station-labels']}).length) return;
        const p = event.features[0].properties;
        const panel = document.createElement('div');
        const title = document.createElement('strong');
        title.textContent = p.id;
        panel.append(title);
        updateTime();
        panel.append(localTime, utcTime);
        const direction = p.speed === 0 ? 'Calm' : p.direction.toFixed(1) + '° from';
        for (const line of [p.speed.toFixed(1) + ' ' + current.unit + ' · ' + direction,
            'Measurement height ' + p.heightMeters.toFixed(1) + ' m AGL',
            'Air temperature ' + p.temperatureC.toFixed(1) + ' °C',
            'Cloud cover ' + p.cloudPercent.toFixed(1) + '%']) {
            const row = document.createElement('div');
            row.textContent = line;
            panel.append(row);
        }
        popup.setLngLat(event.lngLat).setDOMContent(panel).addTo(map);
    });
    return (inputs, legend, newBatch = false) => {
        popup.remove();
        if (newBatch) toggle.checked = true;
        current = inputs && legend?.rows.length ? {...inputs, rows: legend.rows} : null;
        element('stationInputResults').hidden = !current;
        return draw();
    };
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
    let looping = true;
    let timer;
    let runs = [];
    let index = -1;

    function close() {
        list.hidden = true;
        button.setAttribute('aria-expanded', 'false');
    }

    function renderLabel(target, label) {
        const local = /^\d{2}-\d{2}-\d{4} \d{2}:\d{2} .+?(?= \(.* UTC\)$)/m.exec(label);
        if (!local) {
            target.textContent = label;
            return;
        }
        const time = document.createElement('strong');
        time.textContent = local[0];
        target.replaceChildren(label.slice(0, local.index), time, label.slice(local.index + local[0].length));
    }

    function update(loading) {
        previous.disabled = loading || index <= 0;
        next.disabled = loading || index < 0 || index === runs.length - 1;
        button.disabled = loading || runs.length < 2;
        const label = list.children[index]?.textContent || 'Select a timestep';
        renderLabel(element('runName'), label);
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
        timer = setTimeout(() => select((index + 1) % runs.length, {playback: true}), 1000);
    }

    function select(i, {playback = false, preserveView = true} = {}) {
        if (i < 0 || i >= runs.length) return;
        if (!playback) setPlaying(false);
        close();
        list.children[index]?.removeAttribute('aria-current');
        index = i;
        list.children[index].setAttribute('aria-current', 'true');
        update(true);
        load(runs[index], preserveView);
    }

    function reset() {
        setPlaying(false);
        close();
        list.children[index]?.removeAttribute('aria-current');
        index = -1;
        bar.hidden = runs.length < 2;
        update(false);
    }

    play.onclick = () => {
        close();
        setPlaying(!playing);
        if (!playing || button.disabled) return;
        if (index < 0 || index === runs.length - 1) select(0, {playback: true});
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
        bar.hidden = runs.length === 0;
        bar.setAttribute('data-single', String(runs.length === 1));
        list.replaceChildren();
        runs.forEach((run, i) => {
            const option = document.createElement('button');
            option.onclick = () => select(i);
            list.appendChild(option);
        });
        relabel(runs.map(run => run.label));
        if (runs.length) select(0, {preserveView: false});
    }

    function relabel(labels) {
        if (labels.length !== runs.length) return;
        const counts = new Map();
        for (const label of labels) counts.set(label, (counts.get(label) || 0) + 1);
        const names = labels.map((label, i) => counts.get(label) > 1
            ? label + '\n' + runs[i].name.replace(/\.fgbz$/i, '') : label);
        counts.clear();
        for (const name of names) counts.set(name, (counts.get(name) || 0) + 1);
        names.forEach((name, i) => {
            // The same filename can occur in multiple output directories.
            renderLabel(list.children[i], counts.get(name) > 1
                ? labels[i] + '\n' + decodeURI(runs[i].url) : name);
        });
        update(button.disabled);
    }

    function finish() {
        update(false);
        schedule();
    }

    return {replace, reset, relabel, finish};
}

function initializeMapView(map, bridge) {
    if (bridge) window.mapPreferenceSnapshot = restoreMapPreferences(bridge);
    map.fitBounds([[-125, 24], [-66.5, 49.5]], {
        padding: mapPadding(24), pitch: 0, bearing: 0, duration: 0
    });
}

function restoreMapPreferences(bridge) {
    const saved = bridge.preferences || {};
    const values = {};
    function save(changes) {
        Object.assign(values, changes);
        bridge.savePreferences(values);
    }

    // Track explicit choices separately from controls temporarily forced by a run or station selection.
    for (const id of ['basemap', 'boundary', 'showDem', 'demOpacity', 'terrain', 'scale',
        'fire-active', 'fire-recent', 'fire-modis', 'fire-viirs', 'stations', 'vectors',
        'stationInputOpacity', 'stationInputThickness', 'stationInputLength',
        'windOpacity', 'windThickness', 'windLength', 'spacing', 'particles', 'particleDensity',
        'particleSpeed', 'particleThickness', 'showLegend', 'model', 'modelOpacity', 'modelThickness', 'modelLength',
        'modelParticles', 'modelParticleDensity', 'modelParticleSpeed', 'modelParticleThickness',
        'windRaster', 'windRasterOpacity', 'modelRaster', 'modelRasterOpacity']) {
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
        control.addEventListener(range ? 'input' : 'change', () => save({[id]: read()}));
    }

    if (typeof saved.expanded === 'boolean') {
        values.expanded = saved.expanded;
        expandLayers(saved.expanded);
    }
    element('layersToggle').addEventListener('click', () => save({expanded: !element('layerBody').hidden}));

    return () => ({...values});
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
        map.addLayer(layer, map.getLayer('dem-image') ? 'dem-image' : firstWindLayer(map));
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

function bindPercent(id, apply) {
    const input = element(id);
    input.oninput = () => {
        input.nextElementSibling.value = input.value + '%';
        if (apply) apply(Number(input.value) / 100);
    };
    input.oninput();
}

function speedRasterCanvas(width, height, pixels) {
    const canvas = document.createElement('canvas');
    canvas.width = width;
    canvas.height = height;
    canvas.getContext('2d').putImageData(new ImageData(pixels, width, height), 0, 0);

    // MapLibre requests missing mipmaps for square power-of-two canvas textures.
    // Double each column without interpolation, keeping the same geographic bounds.
    if (width !== height || !Number.isInteger(Math.log2(width))) return canvas;
    const expanded = document.createElement('canvas');
    expanded.width = width * 2;
    expanded.height = height;
    const context = expanded.getContext('2d');
    context.imageSmoothingEnabled = false;
    context.drawImage(canvas, 0, 0, expanded.width, height);
    return expanded;
}

function setupSpeedRaster(map, id) {
    const toggle = element(id);
    const opacity = element(id + 'Opacity');
    const status = element(id + 'Status');
    let displayed;
    bindPercent(opacity.id, scale => {
        if (map.getLayer(id)) map.setPaintProperty(id, 'raster-opacity', scale);
    });
    return field => {
        const enabled = toggle.checked && !toggle.disabled;
        element(id + 'Options').disabled = !enabled;
        status.textContent = '';
        if (displayed && displayed !== field) {
            map.removeLayer(id);
            map.removeSource(id);
            displayed = null;
        }
        if (displayed) {
            map.setLayoutProperty(id, 'visibility', enabled ? 'visible' : 'none');
            return;
        }
        if (!enabled || !field) return;
        try {
            const {width, height, pixels, coordinates} = field.speedRaster();
            const canvas = speedRasterCanvas(width, height, pixels);
            map.addSource(id, {type: 'canvas', canvas, animate: false, coordinates});
            const before = id === 'modelRaster' && map.getLayer('windRaster') ? 'windRaster' : 'wind-halo';
            map.addLayer({id, type: 'raster', source: id, paint: {
                'raster-opacity': Number(opacity.value) / 100,
                'raster-resampling': 'nearest', 'raster-fade-duration': 0
            }}, before);
            displayed = field;
        } catch (error) {
            if (map.getSource(id)) map.removeSource(id);
            status.textContent = 'Raster unavailable. ' + error.message;
        }
    };
}

// Read the paired initialization archive only when a model display needs it.
function setupModelWinds(map, popup, modelTracer) {
    const group = element('modelResults');
    const toggle = element('model');
    const status = element('modelStatus');
    const particles = element('modelParticles');
    const flowStatus = element('modelFlowStatus');
    bindPercent('modelParticleDensity', scale => modelTracer.density = scale);
    bindPercent('modelParticleSpeed', scale => modelTracer.speed = scale);
    bindPercent('modelParticleThickness', scale => modelTracer.thickness = scale);
    let flowField;
    const raster = element('modelRaster');
    const updateRaster = setupSpeedRaster(map, 'modelRaster');
    const empty = {type: 'FeatureCollection', features: []};
    let current;
    const modelData = field => field.vectorData(Number(element('modelLength').value) / 100);
    element('modelLength').onchange = () => {
        if (current?.field) map.getSource('model-wind').setData(modelData(current.field));
    };
    map.addSource('model-wind', {type: 'geojson', tolerance: 0, data: empty});
    map.addLayer({id: 'model-arrows', type: 'line', source: 'model-wind',
        layout: {visibility: 'none', 'line-cap': 'round', 'line-join': 'round'},
        paint: {'line-color': ['get', 'color'], 'line-width': 2.5}});
    bindPercent('modelThickness', scale => map.setPaintProperty('model-arrows', 'line-width', 2.5 * scale));
    bindPercent('modelOpacity', scale => map.setPaintProperty('model-arrows', 'line-opacity', scale));
    bindPercent('modelLength');
    map.on('click', 'model-arrows', event => {
        const p = event.features[0].properties;
        popup.setLngLat(event.lngLat).setText('Weather model · ' + p.speed.toFixed(1) + ' ' + current.units +
            ' · ' + (p.calm ? 'Calm' : p.dir + '° from')).addTo(map);
    });

    function update() {
        const visible = toggle.checked && !toggle.disabled;
        element('modelOptions').disabled = !visible;
        map.setLayoutProperty('model-arrows', 'visibility', visible ? 'visible' : 'none');
        updateRaster(current.field);
        const flowing = particles.checked && !particles.disabled;
        const nextField = flowing ? current.field : undefined;
        if (nextField !== flowField) {
            flowField = nextField;
            element('modelParticlesOptions').disabled = !flowField;
            const active = modelTracer.setField(flowField);
            flowStatus.textContent = flowField && !active ? 'No moving wind on a complete grid patch' : '';
        }
        if (!visible && !flowing && (!raster.checked || raster.disabled)) {
            status.textContent = '';
            return;
        }
        status.textContent = current.loaded ? current.note : 'Loading model winds…';
        if (current.loaded || current.loading) return;
        const run = current;
        run.loading = true;
        return readRunArchive(run.url).then(data => readWindFile(data, {model: true})).then(async ({field}) => {
            if (run !== current) return;
            const aboveScale = applyWindScale(field.features, run.rows);
            run.note = aboveScale ? 'Speeds above the legend maximum use the highest color.' : '';
            run.field = field;
            await map.getSource('model-wind').setData(modelData(field), true);
            if (run !== current) return;
            run.loaded = true;
            update();
        }).catch(error => {
            if (run !== current) return;
            group.hidden = true;
            toggle.checked = raster.checked = particles.checked = false;
            update();
            status.textContent = 'Model winds unavailable. ' + error.message;
        });
    }
    let particlesPreferred = particles.checked;
    particles.onchange = () => {
        particlesPreferred = particles.checked;
        return update();
    };
    let rasterPreferred = raster.checked;
    raster.onchange = () => {
        rasterPreferred = raster.checked;
        update();
    };
    let preferred = toggle.checked;
    toggle.onchange = () => {
        preferred = toggle.checked;
        popup.remove();
        return update();
    };
    return (file, legend) => {
        const rows = legend?.recorded ? null : legend?.rows;
        current = {url: file?.modelUrl, units: legend?.unit || speedUnit(file?.units), rows};
        const available = Boolean(current.url && rows?.length);
        group.hidden = toggle.disabled = raster.disabled = particles.disabled = !available;
        particles.checked = available && particlesPreferred;
        toggle.checked = available && preferred;
        raster.checked = available && rasterPreferred;
        map.getSource('model-wind').setData(empty);
        return update();
    };
}

function vectorWidths(scale) {
    // Scale both zoom stops so MapLibre can still interpolate as the user zooms.
    const width = (low, high) => ['interpolate', ['linear'], ['zoom'], 11, low * scale, 16, high * scale];
    return {
        'wind-halo': width(1.1, 3),
        arrows: width(0.7, 1.7)
    };
}

function startMap() {
    const layers = element('layersToggle');
    layers.onclick = () => expandLayers(element('layerBody').hidden);
    expandLayers(element('map').clientWidth >= 540);
    const map = new maplibregl.Map({
        container: 'map', maxZoom: 21,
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
    const modelTracer = new WindTracer(element('modelFlow'), map);
    const tracer = new WindTracer(element('flow'), map);
    let field, filename, units, setModel, setStationInputs;
    let updateRaster;
    const raster = element('windRaster');
    const results = element('simulationResults');
    const vectors = element('vectors');
    for (const button of document.querySelectorAll('.display-row button')) {
        const options = element(button.getAttribute('aria-controls'));
        button.onclick = () => {
            options.hidden = !options.hidden;
            button.setAttribute('aria-expanded', String(!options.hidden));
        };
    }
    const windLength = element('windLength');
    const vectorData = field => field.vectorData(Number(windLength.value) / 100);
    const spacing = element('spacing');
    const showLegend = element('showLegend');
    const legend = element('legend');
    let currentLegend;
    map.on('themechange', () => {
        if (currentLegend?.rows.length) updateSpeedKey(currentLegend, units);
    });

    function updateVectors() {
        const visible = vectors.checked;
        element('vectorsOptions').disabled = !field || !visible;
        for (const id of ['wind-halo', 'arrows'])
            map.setLayoutProperty(id, 'visibility', visible ? 'visible' : 'none');
        if (!visible) popup.remove();
    }
    vectors.onchange = updateVectors;
    showLegend.onchange = () => {
        legend.hidden = !showLegend.checked || showLegend.disabled;
    };
    const picker = createRunPicker(load);
    let loadRevision = 0;

    function updateFlow() {
        const enabled = field && element('particles').checked;
        element('particlesOptions').disabled = !enabled;
        const active = tracer.setField(enabled ? field : null);
        element('flowStatus').textContent = !enabled ? '' : active
            ? 'Relative particle speed' : 'No moving wind on a complete grid patch';
    }
    element('particles').onchange = updateFlow;

    function clearWind() {
        ++loadRevision;
        field = filename = undefined;
        results.hidden = true;
        popup.remove();
        map.getSource('wind').setData({type: 'FeatureCollection', features: []});
        picker.reset();
        element('particles').disabled = true;
        map.fire('windbounds', {bounds: null});
        element('counts').textContent = '';
        vectors.disabled = showLegend.disabled = element('clearWind').disabled = true;
        updateVectors();
        raster.disabled = true;
        updateRaster(null);
        setModel(null);
        setStationInputs(null);
        currentLegend = null;
        displayLegend(null);
        legend.hidden = true;
        updateFlow();
        statusText('');
    }

    async function load(file, preserveView) {
        if (!file) return;
        const revision = ++loadRevision;
        const progress = preserveView ? undefined : count => {
            if (revision === loadRevision) statusText('Reading ' + count.toLocaleString() + ' cells…');
        };
        if (!preserveView) statusText('Loading wind data…');
        try {
            const archive = await readRunArchive(file.url);
            const next = await readWindFile(archive, {progress});
            if (revision !== loadRevision) return;
            popup.remove();
            // MapLibre's second argument requests completion of the worker update.
            const windReady = map.getSource('wind').setData(vectorData(next.field), true);
            field = next.field;
            results.hidden = false;
            element('particles').disabled = false;
            updateFlow();
            filename = file.name;
            units = next.legend.unit || speedUnit(file.units);
            element('counts').textContent = next.field.count.toLocaleString() + ' cells';
            vectors.disabled = element('clearWind').disabled = false;
            updateVectors();
            raster.disabled = false;
            updateRaster(field);
            const modelReady = setModel(file, next.legend);
            const inputsReady = setStationInputs(next.inputs, next.legend, !preserveView);
            currentLegend = next.legend;
            showLegend.disabled = !displayLegend(currentLegend, units);
            showLegend.onchange();
            map.fire('windbounds', {bounds: field.bounds, preserveView});
            await Promise.all([windReady, modelReady, inputsReady]);
            if (revision !== loadRevision) return;
            await new Promise(resolve => {
                map.once('render', resolve);
                map.triggerRepaint();
            });
            if (revision !== loadRevision) return;
            statusText('');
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
            modelTracer.restart();
        }
        scale.oninput = updateTerrain;
        terrain.disabled = false;
        terrain.onchange = () => {
            element('terrainError').textContent = '';
            element('relief').hidden = !terrain.checked;
            updateTerrain();
            map.easeTo({pitch: terrain.checked ? 55 : 0, duration: 450});
        };
        map.addSource('wind', {
            type: 'geojson', tolerance: 0, data: {type: 'FeatureCollection', features: []}
        });
        const widths = vectorWidths(1);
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
            if (map.queryRenderedFeatures(event.point, {layers: ['station-input-halo']}).length) return;
            const {properties} = event.features[0];
            const direction = properties.calm ? 'Calm' : properties.dir + '° from';
            popup.setLngLat(event.lngLat)
                .setText('Speed ' + properties.speed.toFixed(1) + ' ' + (units || 'output units') + ' · ' + direction)
                .addTo(map);
        });

        // Rebuild the full GeoJSON only when the slider position is committed.
        windLength.onchange = () => {
            if (field) map.getSource('wind').setData(vectorData(field));
        };
        spacing.onchange = event => {
            const stride = Number(event.target.value);
            for (const id of ['wind-halo', 'arrows']) {
                map.setFilter(id, ['>=', ['get', 'stride'], stride]);
            }
        };
        element('clearWind').onclick = clearWind;
        connectMap(picker, clearWind, map, bridge => {
            initializeMapView(map, bridge);
            element('relief').hidden = !terrain.checked;
            updateTerrain();
            updateRaster = setupSpeedRaster(map, 'windRaster');
            raster.onchange = () => updateRaster(field);
            setModel = setupModelWinds(map, popup, modelTracer);
            bindPercent('windOpacity', scale => {
                for (const id of ['wind-halo', 'arrows'])
                    map.setPaintProperty(id, 'line-opacity', scale);
            });
            bindPercent('windThickness', scale => {
                for (const [id, width] of Object.entries(vectorWidths(scale)))
                    map.setPaintProperty(id, 'line-width', width);
            });
            bindPercent('windLength');
            bindPercent('particleDensity', scale => tracer.density = scale);
            bindPercent('particleSpeed', scale => tracer.speed = scale);
            bindPercent('particleThickness', scale => tracer.thickness = scale);
            spacing.onchange({target: spacing});
            updateVectors();
            setupFireLayers(map, popup);
            setStationInputs = setupStationInputs(map, bridge);
            setupBasemaps(map);
            statusText('');
        });
    });
}
