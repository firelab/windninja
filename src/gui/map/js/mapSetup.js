'use strict';

function domainCorners([west, south, east, north]) {
    return [[west, south], [west, north], [east, north], [east, south]];
}

function domainBounds(a, b) {
    return [Math.min(a.lng, b.lng), Math.min(a.lat, b.lat),
            Math.max(a.lng, b.lng), Math.max(a.lat, b.lat)];
}

function setupMapInputs(map, bridge) {
    element('setupTools').hidden = false;
    setupDemOverlay(map, bridge);
    const fit = element('fitDomain');
    const empty = {type: 'FeatureCollection', features: []};
    const setStations = setupStationLayer(map, empty);
    let state = {box: [], dem: []}, handles = [], start, windBounds;
    const canvas = map.getCanvas();

    for (const id of ['dem', 'domain']) {
        map.addSource(id, {type: 'geojson', data: empty});
        map.addLayer({id: id + '-halo', type: 'line', source: id,
            paint: {'line-color': 'white', 'line-width': 5}});
        map.addLayer({id, type: 'line', source: id,
            paint: {'line-color': id === 'dem' ? '#18262d' : '#0075bb', 'line-width': 2.5}});
    }

    const boundary = element('boundary');
    boundary.onchange = () => {
        for (const id of ['dem', 'dem-halo'])
            map.setLayoutProperty(id, 'visibility', boundary.checked ? 'visible' : 'none');
    };

    function outline(id, points) {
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
        map.fitBounds(bounds, {padding: mapPadding(35), maxZoom: 19, duration: 0});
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
        element('drawHint').hidden = !state.drawing;
        if (state.drawing) expandLayers(false);
        canvas.style.cursor = state.drawing ? 'crosshair' : '';
        updateFit();
        boundary.disabled = !state.dem.length;
        outline('dem', state.dem);
        renderBox();
        if (changed && !fit.disabled && !state.drawing) fitDomain();
        setStations(state.stations);
    }
    bridge.setupChanged.connect(sync);
    sync();

    // Capture the drag even if the pointer leaves the canvas. Use geographic
    // corners so the result remains north-aligned on a rotated map.
    function position(event) {
        const rect = canvas.getBoundingClientRect();
        return map.unproject([event.clientX - rect.left, event.clientY - rect.top]);
    }
    canvas.addEventListener('pointerdown', event => {
        if (!state.drawing || event.button !== 0 || !event.isPrimary) return;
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
        commit(box);
    });
    canvas.addEventListener('pointercancel', () => {
        start = null;
        renderBox();
    });
}

function setupStationLayer(map, empty) {
    const toggle = element('stations');
    const status = element('stationStatus');
    const popup = new maplibregl.Popup();
    let request, timer, loadedUrl, count;
    map.addSource('stations', {type: 'geojson', data: empty});
    map.addLayer({id: 'stations', type: 'circle', source: 'stations',
        paint: {'circle-radius': 6, 'circle-stroke-width': 1.5, 'circle-stroke-color': 'white'}});

    async function refresh(url) {
        const controller = new AbortController();
        request = controller;
        status.textContent = 'Loading stations…';
        try {
            const response = await fetch(url, {signal: controller.signal});
            if (!response.ok) throw new Error();
            const data = await response.json();
            if (controller.signal.aborted) return;
            if (!Array.isArray(data.features)) throw new Error();
            map.getSource('stations').setData(data);
            loadedUrl = url;
            count = data.features.length;
            status.textContent = count + ' stations';
        } catch (error) {
            if (controller.signal.aborted) return;
            loadedUrl = undefined;
            map.getSource('stations').setData(empty);
            status.textContent = 'Synoptic stations unavailable.';
        }
    }

    function schedule() {
        clearTimeout(timer);
        request?.abort();
        const visible = toggle.checked && !document.hidden;
        map.setLayoutProperty('stations', 'visibility', visible ? 'visible' : 'none');
        if (!visible) {
            popup.remove();
            status.textContent = '';
            return;
        }
        const url = stationUrl(map.getBounds());
        if (url === loadedUrl) {
            status.textContent = count + ' stations';
            return;
        }
        timer = setTimeout(() => refresh(url), 300);
    }
    toggle.onchange = schedule;
    map.on('moveend', () => { if (toggle.checked) schedule(); });
    document.addEventListener('visibilitychange', schedule);
    map.on('click', 'stations', event => {
        const {properties: p, geometry} = event.features[0];
        popup.setLngLat(geometry.coordinates.slice(0, 2))
            .setText([p.name, p.stid, p.state, p.elevation != null ? p.elevation + ' ft' : '', p.status]
                .filter(Boolean).join(' · ')).addTo(map);
    });
    return ids => map.setPaintProperty('stations', 'circle-color',
        ['case', ['in', ['get', 'stid'], ['literal', ids]], '#d32929', '#1263bd']);
}

function setupDemOverlay(map, bridge) {
    const toggle = element('showDem');
    const status = element('demStatus');
    const opacity = element('demOpacity');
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
        toggle.disabled = opacity.disabled = !image.url;
        status.textContent = image.name || '';
        if (!image.url) {
            if (image.name) status.textContent += ' · DEM preview unavailable';
            return;
        }
        // Keep wind vectors above the DEM and the selected basemap below it.
        map.addSource('dem-image', {type: 'image', url: image.url, coordinates: image.corners});
        map.addLayer({id: 'dem-image', type: 'raster', source: 'dem-image',
            paint: {'raster-opacity': Number(opacity.value) / 100, 'raster-fade-duration': 0}}, 'wind-halo');
        toggle.onchange();
        status.textContent += ' · Dark to light: low to high elevation';
    });
    bridge.requestDem();
}
