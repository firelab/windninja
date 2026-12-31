'use strict';

function domainCorners([west, south, east, north]) {
    return [[west, south], [west, north], [east, north], [east, south]];
}

function domainBounds(a, b) {
    return [Math.min(a.lng, b.lng), Math.min(a.lat, b.lat),
            Math.max(a.lng, b.lng), Math.max(a.lat, b.lat)];
}

function domainMeasurements(points, demMeters) {
    if (!points.length) return [];
    // The left and top edges start at SW and NW. DEM rings start at NE.
    const [sw, nw, ne] = demMeters ? [points[2], points[3], points[0]] : points;
    const radians = Math.PI / 180;
    // WGS84 semi-major axis and eccentricity squared.
    const a = 6378137, e2 = 0.00669437999014;
    // Integrate the meridional radius with Simpson's rule over at most 5° per panel.
    function meridianLength(south, north) {
        const radius = phi => a * (1 - e2) / (1 - e2 * Math.sin(phi) ** 2) ** 1.5;
        const panels = Math.max(1, Math.ceil((north - south) / 5));
        const step = (north - south) * radians / panels;
        let sum = 0;
        for (let i = 0; i < panels; ++i) {
            const start = south * radians + i * step;
            sum += radius(start) + 4 * radius(start + step / 2) + radius(start + step);
        }
        return sum * step / 6;
    }
    return [[sw, nw], [nw, ne]].map(([[lng, lat], [x, y]], i) => {
        const position = [(lng + x) / 2, (lat + y) / 2];
        if (demMeters) return {position, meters: demMeters[1 - i]};
        if (i === 0) return {position, meters: meridianLength(lat, y)};
        const phi = lat * radians;
        const scale = Math.sqrt(1 - e2 * Math.sin(phi) ** 2);
        const meters = Math.abs(x - lng) * radians * a * Math.cos(phi) / scale;
        return {position, meters};
    });
}

function distanceLabel(meters) {
    const format = value => value > 0 && value < 0.05 ? '<0.1' : value.toFixed(1);
    return format(meters / 1609.344) + ' mi\n' + format(meters / 1000) + ' km';
}

function setupMapInputs(map, bridge) {
    element('setupTools').hidden = false;
    setupDemOverlay(map, bridge);
    const fit = element('fitDomain');
    const empty = {type: 'FeatureCollection', features: []};
    const selectRectangle = setupStationLayer(map, empty, bridge);
    let rectangle = false;
    let state = {box: [], dem: []}, handles = [], start, windBounds;
    const canvas = map.getCanvas();

    for (const id of ['dem', 'domain']) {
        map.addSource(id, {type: 'geojson', data: empty});
        map.addLayer({id: id + '-halo', type: 'line', source: id,
            paint: {'line-color': 'white', 'line-width': 5}});
        map.addLayer({id, type: 'line', source: id,
            paint: {'line-color': id === 'dem' ? '#18262d' : '#0075bb', 'line-width': 2.5}});
    }

    const labels = [];
    function measure(box) {
        const edges = box.length ? domainMeasurements(box) :
            boundary.checked ? domainMeasurements(state.dem, state.demMeters) : [];
        while (labels.length > edges.length) labels.pop().remove();
        edges.forEach(({position, meters}, i) => {
            if (!labels[i]) {
                const node = document.createElement('div');
                node.className = 'domain-distance';
                labels[i] = new maplibregl.Marker({element: node}).setLngLat(position).addTo(map);
            }
            labels[i].getElement().textContent = distanceLabel(meters);
            labels[i].setLngLat(position);
        });
    }

    const boundary = element('boundary');
    boundary.onchange = () => {
        for (const id of ['dem', 'dem-halo'])
            map.setLayoutProperty(id, 'visibility', boundary.checked ? 'visible' : 'none');
        measure(state.box.length ? domainCorners(state.box) : []);
    };

    function outline(id, points) {
        if (id === 'domain' && !(rectangle && start)) measure(points);
        map.getSource(id).setData(points.length ? {
            type: 'Feature', properties: {},
            geometry: {type: 'LineString', coordinates: [...points, points[0]]}
        } : empty);
    }

    function updateFit() {
        fit.disabled = !state.box.length && !state.dem.length && !windBounds;
    }

    function fitDomain() {
        const points = state.box.length ? domainCorners(state.box) :
            state.dem.length ? state.dem : windBounds ? domainCorners(windBounds) : [];
        if (!points.length) return;
        const bounds = new maplibregl.LngLatBounds();
        points.forEach(point => bounds.extend(point));
        map.fitBounds(bounds, {padding: mapPadding(48), maxZoom: 19, duration: 0});
    }
    fit.onclick = fitDomain;
    map.on('windbounds', event => {
        windBounds = event.bounds;
        updateFit();
        if (windBounds && !event.preserveView) {
            map.fitBounds(windBounds, {pitch: map.getTerrain() ? map.getPitch() : 0,
                bearing: map.getBearing(), padding: mapPadding(40), duration: 0, maxZoom: 19});
        }
    });

    function commit(box) {
        const [west, south, east, north] = box;
        if (west >= -180 && east <= 180 && west < east && south < north) {
            bridge.selectDomain(north, south, east, west);
        } else {
            renderBox();
        }
    }

    function renderBox() {
        handles.forEach(marker => marker.remove());
        handles = [];
        const corners = state.box.length ? domainCorners(state.box) : [];
        outline('domain', corners);
        if (!state.editable || state.drawing) return;
        corners.forEach((corner, i) => {
            const node = document.createElement('div');
            node.className = 'domain-handle';
            node.title = 'Drag to resize download area';
            const marker = new maplibregl.Marker({element: node, draggable: true})
                .setLngLat(corner).addTo(map);
            const opposite = maplibregl.LngLat.convert(corners[(i + 2) % 4]);
            const bounds = () => domainBounds(opposite, marker.getLngLat());
            marker.on('drag', () => outline('domain', domainCorners(bounds())));
            marker.on('dragend', () => commit(bounds()));
            handles.push(marker);
        });
    }

    function sync() {
        const next = bridge.setup;
        if (!next.dem) return;
        const changed = JSON.stringify([next.dem, next.box]) !== JSON.stringify([state.dem, state.box]);
        state = next;
        start = null;
        rectangle = bridge.stationSetup.rectangle;
        element('drawHint').hidden = !state.drawing && !rectangle;
        element('drawHint').textContent = rectangle ? 'Drag across the map to add stations' :
            'Drag across the map to select the download area';
        if (state.drawing || rectangle) expandLayers(false);
        canvas.style.cursor = state.drawing || rectangle ? 'crosshair' : '';
        updateFit();
        element('boundaryRow').hidden = boundary.disabled = !state.dem.length;
        outline('dem', state.dem);
        renderBox();
        if (changed && !fit.disabled && !state.drawing) fitDomain();
    }
    bridge.stationSetupChanged.connect(() => {
        if (rectangle !== bridge.stationSetup.rectangle) sync();
    });
    boundary.onchange();
    bridge.setupChanged.connect(sync);
    sync();

    // Capture the drag even if the pointer leaves the canvas. Use geographic
    // corners so the result remains north-aligned on a rotated map.
    function position(event) {
        const rect = canvas.getBoundingClientRect();
        return map.unproject([event.clientX - rect.left, event.clientY - rect.top]);
    }
    canvas.addEventListener('pointerdown', event => {
        if ((!state.drawing && !rectangle) || event.button !== 0 || !event.isPrimary) return;
        event.preventDefault();
        canvas.setPointerCapture(event.pointerId);
        start = position(event);
    });
    canvas.addEventListener('pointermove', event => {
        if (start && event.isPrimary)
            outline('domain', domainCorners(domainBounds(start, position(event))));
    });
    canvas.addEventListener('pointerup', event => {
        if (!start || !event.isPrimary) return;
        const box = domainBounds(start, position(event));
        start = null;
        if (rectangle) {
            renderBox();
            selectRectangle(box);
        } else commit(box);
    });
    canvas.addEventListener('pointercancel', () => {
        start = null;
        renderBox();
    });
}

function setupStationLayer(map, empty, bridge) {
    const toggle = element('stations');
    const status = element('stationStatus');
    const popup = new maplibregl.Popup({maxWidth: 'min(440px, 90vw)', offset: 10});
    let config = {active: null}, manual = toggle.checked, request, timer, loadedUrl, reported;
    let stations = [], candidates = [];
    map.addSource('stations', {type: 'geojson', data: empty});
    // Keep markers above labels so a click on a dot always targets that station.
    const stationLayers = ['stations', 'station-labels'];
    map.addLayer({id: 'station-labels', type: 'symbol', source: 'stations', minzoom: 8,
        layout: {
            'text-field': ['get', 'id'],
            'text-size': 13,
            'text-variable-anchor': ['right', 'left', 'bottom', 'top'],
            'text-radial-offset': 0.85,
            'text-padding': 4,
            'symbol-sort-key': ['case', ['get', 'selected'], 0, 1]
        },
        paint: {'text-color': '#172d3b', 'text-halo-color': '#ffffff', 'text-halo-width': 2}});
    map.addLayer({id: 'stations', type: 'circle', source: 'stations',
        paint: {'circle-radius': 6, 'circle-stroke-width': ['case', ['get', 'selected'], 3, 1.5],
            'circle-stroke-color': ['case', ['get', 'selected'], '#ffda24', 'white'],
            'circle-color': ['get', 'color']}});

    function render() {
        const selected = new Set(config.selected);
        const features = [];
        candidates = [];
        for (const s of stations) {
            if (s.LONGITUDE == null || s.LATITUDE == null) continue;
            const coordinates = [Number(s.LONGITUDE), Number(s.LATITUDE)];
            if (!s.STID || !coordinates.every(Number.isFinite)) continue;
            const p = {id: s.STID, name: s.NAME, elevation: s.ELEVATION, state: s.STATE,
                status: s.STATUS, selected: selected.has(s.STID), color: '#1263bd'};
            if (p.selected) p.color = '#13804b';
            if (config.active) candidates.push({coordinates, properties: p});
            features.push({type: 'Feature', properties: p, geometry: {type: 'Point', coordinates}});
        }
        map.getSource('stations').setData({type: 'FeatureCollection', features});
        status.textContent = features.length + ' stations';
        if (config.active && loadedUrl && reported !== config.revision) {
            reported = config.revision;
            const rows = candidates.map(({properties: {id, name, elevation}}) =>
                ({id, name, elevation}));
            bridge.reportStations(config.revision, rows, true);
        }
    }

    async function refresh(url) {
        const controller = new AbortController();
        request = controller;
        status.textContent = 'Loading stations…';
        try {
            const response = await fetch(url, {signal: controller.signal});
            if (!response.ok) throw new Error();
            const data = await response.json();
            if (controller.signal.aborted) return;
            // Synoptic response code 2 indicates a successful query with no matches.
            const code = Number(data.SUMMARY?.RESPONSE_CODE);
            if (code !== 2 && ((code && code !== 1) || !Array.isArray(data.STATION)))
                throw new Error();
            stations = data.STATION || [];
            loadedUrl = url;
            reported = undefined;
            render();
        } catch (error) {
            if (controller.signal.aborted) return;
            status.textContent = 'Synoptic stations unavailable.';
            if (config.active)
                bridge.reportStations(config.revision, [], false);
        }
    }

    function schedule() {
        clearTimeout(timer);
        request?.abort();
        const visible = toggle.checked && !document.hidden;
        for (const id of stationLayers)
            map.setLayoutProperty(id, 'visibility', visible ? 'visible' : 'none');
        if (!visible) {
            popup.remove();
            status.textContent = '';
            return;
        }
        const url = stationUrl(map.getBounds());
        if (url === loadedUrl) render();
        else {
            // A pan changes the candidate set, even within the same DEM revision.
            // Keep explicit selections in Qt but disable bulk actions immediately.
            loadedUrl = reported = undefined;
            stations = candidates = [];
            map.getSource('stations').setData(empty);
            if (config.active) bridge.reportStations(config.revision, [], true);
            timer = setTimeout(() => refresh(url), 300);
        }
    }

    function syncStations() {
        const next = bridge.stationSetup;
        const changed = next.active !== config.active || next.revision !== config.revision;
        config = Object.assign({}, next);
        popup.remove();
        toggle.disabled = !!config.active;
        toggle.checked = config.active || manual;
        if (changed) {
            reported = undefined;
            candidates = [];
            map.getSource('stations').setData(empty);
            schedule();
        } else if (toggle.checked && loadedUrl) render();
    }
    toggle.onchange = () => { manual = toggle.checked; schedule(); };
    map.on('moveend', () => { if (toggle.checked) schedule(); });
    document.addEventListener('visibilitychange', schedule);
    bridge.stationSetupChanged.connect(syncStations);
    bridge.timeZoneChanged?.connect(() => popup.remove());
    syncStations();

    map.on('click', stationLayers, event => {
        const {properties: p, geometry} = event.features[0];
        if (config.active) {
            if (!config.rectangle) bridge.chooseStations(config.revision, [p.id], false);
            return;
        }
        showStationHistory(map, popup, geometry.coordinates.slice(0, 2), p, p.selected ? config.period : null, bridge.timeZoneId);
    });
    return ([west, south, east, north]) => {
        const ids = candidates.filter(({coordinates: [x, y]}) =>
            x >= west && x <= east && y >= south && y <= north).map(c => c.properties.id);
        bridge.chooseStations(config.revision, ids, true);
    };
}

function firstWindLayer(map) {
    if (map.getLayer('modelRaster')) return 'modelRaster';
    if (map.getLayer('windRaster')) return 'windRaster';
    return 'wind-halo';
}

function setupDemOverlay(map, bridge) {
    const toggle = element('showDem');
    const status = element('demStatus');
    const opacity = element('demOpacity');
    element('demPercent').textContent = opacity.value + '%';
    opacity.oninput = () => {
        element('demPercent').textContent = opacity.value + '%';
        map.setPaintProperty('dem-image', 'raster-opacity', Number(opacity.value) / 100);
    };
    toggle.onchange = () => {
        opacity.disabled = !toggle.checked;
        map.setLayoutProperty('dem-image', 'visibility', toggle.checked ? 'visible' : 'none');
    };
    bridge.demReady.connect(image => {
        if (map.getLayer('dem-image')) map.removeLayer('dem-image');
        if (map.getSource('dem-image')) map.removeSource('dem-image');
        element('demLayer').hidden = toggle.disabled = opacity.disabled = !image.url;
        status.textContent = image.name || '';
        if (!image.url) {
            if (image.name) status.textContent += ' · DEM preview unavailable';
            return;
        }
        // Keep wind vectors above the DEM and the selected basemap below it.
        map.addSource('dem-image', {type: 'image', url: image.url, coordinates: image.corners});
        map.addLayer({id: 'dem-image', type: 'raster', source: 'dem-image',
            paint: {'raster-opacity': Number(opacity.value) / 100, 'raster-fade-duration': 0}}, firstWindLayer(map));
        toggle.onchange();
        status.textContent += ' · Dark to light: low to high elevation';
    });
    bridge.requestDem();
}
