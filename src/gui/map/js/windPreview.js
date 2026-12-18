'use strict';

const element = id => document.getElementById(id);

function statusText(text, error = false) {
    element('message').textContent = text;
    element('message').classList.toggle('error', error);
}

async function readWindFile(file) {
    const zip = await JSZip.loadAsync(file);
    const entries = zip.file(/\.fgb$/i);
    if (entries.length !== 1) throw new Error('Select a WindNinja archive containing one .fgb file.');
    const data = await entries[0].async('uint8array');
    const field = new WindField();
    for await (const feature of flatgeobuf.deserialize(data)) {
        field.add(feature);
        if (field.count % 8192 === 0) {
            statusText('Reading ' + field.count.toLocaleString() + ' cells…');
            await new Promise(resolve => setTimeout(resolve, 0));
        }
    }
    if (!field.count) throw new Error('This archive contains no wind vectors.');
    const legend = zip.file(/_legend\.bmp$/i)[0];
    return {field, legend: legend ? await legend.async('blob') : null};
}

function setupBasemaps(map) {
    const selector = element('basemap');
    const layers = [];
    let forestStyle;
    let revision = 0;

    function addLayer(layer) {
        map.addLayer(layer, 'wind-halo');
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
                if (!response.ok) throw new Error(response.statusText);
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
    selector.onchange = () => select().catch(() => {
        element('tileError').textContent = 'Basemap unavailable. Try another basemap.';
    });
    selector.onchange();
}

function startPreview() {
    const map = new maplibregl.Map({
        container: 'map', center: [-110, 45], zoom: 4, maxZoom: 21,
        renderWorldCopies: false, maxPitch: 75,
        style: {
            version: 8, sources: {},
            layers: [{id: 'paper', type: 'background', paint: {'background-color': '#e2e9ec'}}]
        }
    });
    map.addControl(new maplibregl.NavigationControl({visualizePitch: true}));
    new ResizeObserver(() => map.resize()).observe(element('map'));
    const popup = new maplibregl.Popup();
    const tracer = new WindTracer(element('flow'), map);
    let field, filename;

    function updateFlow() {
        const enabled = element('particles').checked;
        const active = tracer.setField(enabled ? field : null);
        element('flowStatus').textContent = !enabled ? '' : active
            ? 'Relative particle speed' : 'No moving wind on a complete grid patch';
    }
    element('particles').onchange = updateFlow;

    function fit() {
        map.fitBounds(field.bounds, {pitch: map.getTerrain() ? map.getPitch() : 0,
            bearing: map.getBearing(), padding: 40, duration: 0, maxZoom: 19});
    }

    async function load(file) {
        if (!file) return;
        element('open').disabled = true;
        statusText('Reading ' + file.name + '…');
        try {
            const next = await readWindFile(file);
            popup.remove();
            map.getSource('wind').setData({type: 'FeatureCollection', features: next.field.features});
            field = next.field;
            element('particles').disabled = false;
            updateFlow();
            filename = file.name;
            element('counts').textContent = next.field.count.toLocaleString() + ' cells';
            const legend = element('legend');
            if (legend.src) URL.revokeObjectURL(legend.src);
            legend.removeAttribute('src');
            legend.hidden = !next.legend;
            if (next.legend) legend.src = URL.createObjectURL(next.legend);
            element('fit').disabled = false;
            fit();
            statusText(filename + ' · Click a symbol to inspect exported values');
        } catch (error) {
            statusText('Cannot load ' + file.name + '. ' + error.message +
                (filename ? ' Still showing ' + filename : ''), true);
        } finally {
            element('open').disabled = false;
        }
    }

    map.on('error', event => {
        if (event.sourceId === 'elevation') {
            if (map.getTerrain()) element('terrainError').textContent = 'Elevation tiles unavailable.';
        } else if (event.sourceId && event.sourceId !== 'wind') {
            element('tileError').textContent = 'Some basemap tiles could not load.';
        } else {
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
            map.easeTo({pitch: terrain.checked ? 55 : 0, duration: 450});
        };
        map.addSource('wind', {
            type: 'geojson', tolerance: 0, data: {type: 'FeatureCollection', features: []}
        });
        const width = (low, high) => ['interpolate', ['linear'], ['zoom'], 11, low, 16, high];
        for (const [id, color, lineWidth] of [
            ['wind-halo', '#ffffff', width(1.1, 3)],
            ['arrows', ['get', 'color'], width(0.7, 1.7)]
        ]) {
            map.addLayer({
                id, type: 'line', source: 'wind',
                layout: {'line-cap': 'round', 'line-join': 'round'},
                paint: {'line-color': color, 'line-width': lineWidth, 'line-opacity': 0.94}
            });
        }
        map.on('click', 'wind-halo', event => {
            const {properties} = event.features[0];
            const direction = properties.calm ? 'Calm' : properties.dir + '° from';
            popup.setLngLat(event.lngLat)
                .setText('Speed ' + properties.speed + ' (output units) · ' + direction)
                .addTo(map);
        });
        element('spacing').onchange = event => {
            const stride = Number(event.target.value);
            for (const id of ['wind-halo', 'arrows']) {
                map.setLayoutProperty(id, 'visibility', stride ? 'visible' : 'none');
                map.setFilter(id, ['>=', ['get', 'stride'], stride]);
            }
        };
        element('fit').onclick = fit;
        element('open').disabled = false;
        element('open').onclick = () => element('file').click();
        element('file').onchange = event => {
            load(event.target.files[0]);
            event.target.value = '';
        };
        setupBasemaps(map);
        statusText('Open a WindNinja .fgbz file to preview the wind field.');
    });
}

try {
    startPreview();
} catch (error) {
    statusText('MapLibre could not start. Check WebGL support or use the main map. ' + error.message, true);
}
