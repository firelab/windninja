'use strict';

// ArcGIS dates are UTC milliseconds. Apply the time filters on the server
// so the historical incident layer never downloads an entire fire season.
function fireFeeds(now) {
    const satellite = 'https://services9.arcgis.com/RHVPKKiFTONKtxq3/arcgis/rest/services/';
    const nifc = 'https://services3.arcgis.com/T4QMspbfLg3qTGWY/arcgis/rest/services/WFIGS_';
    const since = hours => "TIMESTAMP '" +
        new Date(now - hours * 3600000).toISOString().slice(0, 19).replace('T', ' ') + "'";
    const week = since(7 * 24);
    const fields = 'IrwinID,IncidentName,IncidentTypeCategory,FireDiscoveryDateTime,FireOutDateTime,IncidentSize,PercentContained';
    const types = "IncidentTypeCategory IN ('WF','RX','CX')";
    return {
        modis: {
            url: satellite + 'MODIS_Thermal_v1/FeatureServer/0',
            fields: 'ACQ_DATE,SATELLITE', where: 'ACQ_DATE >= ' + since(48)
        },
        viirs: {
            url: satellite + 'Satellite_VIIRS_Thermal_Hotspots_and_Fire_Activity/FeatureServer/0',
            fields: 'acq_time,satellite', where: 'acq_time >= ' + since(48)
        },
        recent: {
            url: nifc + 'Incident_Locations/FeatureServer/0', fields,
            where: types + ' AND IsValid = 1 AND IsQuarantined = 0 AND ' +
                '(FireDiscoveryDateTime >= ' + week + ' OR FireOutDateTime >= ' + week + ')'
        },
        active: {
            url: nifc + 'Incident_Locations_Current/FeatureServer/0', fields, where: types
        },
        perimeters: {
            url: nifc + 'Interagency_Perimeters_Current/FeatureServer/0',
            fields: 'poly_IncidentName', where: '1=1', format: 'geojson'
        }
    };
}

async function fetchFireData(feed, bounds, signal, zoom) {
    const query = new URLSearchParams({
        f: feed.format || 'json', where: feed.where, outFields: 'OBJECTID,' + feed.fields,
        geometryType: 'esriGeometryEnvelope', geometry: bounds.join(','),
        spatialRel: 'esriSpatialRelIntersects', inSR: '4326', outSR: '4326',
        returnGeometry: 'true', orderByFields: 'OBJECTID ASC', resultRecordCount: '2000'
    });
    // Simplify perimeter vertices to about half a map pixel in output degrees.
    if (feed.format === 'geojson')
        query.set('maxAllowableOffset', (360 / (1024 * 2 ** zoom)).toFixed(9));
    const rows = [];
    // Limit work on very broad views. Never present a truncated result as complete.
    for (let page = 0; page < 10; ++page) {
        query.set('resultOffset', String(page * 2000));
        const response = await fetch(feed.url + '/query?' + query, {signal});
        if (!response.ok) throw new Error('Fire service unavailable');
        const data = await response.json();
        if (data.error || !Array.isArray(data.features)) throw new Error('Fire query failed');
        rows.push(...data.features);
        if (!data.exceededTransferLimit && !data.properties?.exceededTransferLimit) return {rows, partial: false};
    }
    return {rows, partial: true};
}

function fireFeatures(results) {
    const features = [];
    const current = new Set((results.active || []).map(row => row.attributes.IrwinID).filter(Boolean));
    for (const [layer, rows] of Object.entries(results)) {
        for (const {attributes: p, geometry} of rows) {
            if (!Number.isFinite(geometry?.x) || !Number.isFinite(geometry?.y)) continue;
            if (layer === 'recent' && current.has(p.IrwinID)) continue;
            const properties = {layer};
            if (layer === 'modis' || layer === 'viirs') {
                properties.time = p.ACQ_DATE ?? p.acq_time;
                properties.satellite = p.SATELLITE || p.satellite;
            } else {
                properties.name = p.IncidentName || 'Unnamed incident';
                properties.type = {WF: 'Wildfire', RX: 'Prescribed fire', CX: 'Complex'}[p.IncidentTypeCategory];
                properties.time = p.FireDiscoveryDateTime;
                properties.out = p.FireOutDateTime;
                properties.acres = p.IncidentSize;
                properties.contained = p.PercentContained;
            }
            features.push({type: 'Feature', properties,
                geometry: {type: 'Point', coordinates: [geometry.x, geometry.y]}});
        }
    }
    return {type: 'FeatureCollection', features};
}

function fireDescription(p) {
    const utc = time => new Date(time).toISOString().slice(0, 16).replace('T', ' ') + ' UTC';
    if (!p.name) {
        return [p.layer.toUpperCase() + ' hotspot', p.satellite, p.time && utc(p.time)]
            .filter(Boolean).join(' · ');
    }
    return [p.name, p.type, p.acres != null && p.acres.toLocaleString() + ' acres',
        p.contained != null && p.contained + '% contained', p.time && 'Discovered ' + utc(p.time),
        p.out && 'Out ' + utc(p.out), 'NIFC'].filter(Boolean).join(' · ');
}

function setupFireLayers(map, popup) {
    const colors = {modis: '#e74b12', viirs: '#ffbf23', recent: '#775196', active: '#b81440'};
    const results = {};
    const ids = [];
    // GeoJSON preserves multipart boundaries and holes. Leave the interior
    // transparent so terrain, hotspots and wind vectors remain visible.
    map.addSource('fire-perimeters', {type: 'geojson', data: {type: 'FeatureCollection', features: []}});
    for (const [id, color, width] of [['fire-outline-halo', '#ffffff', 4], ['fire-outline', colors.active, 2]]) {
        map.addLayer({id, type: 'line', source: 'fire-perimeters', layout: {'line-join': 'round'},
            paint: {'line-color': color, 'line-width': width}});
    }
    map.addSource('fire', {type: 'geojson', data: fireFeatures(results)});
    for (const [key, color] of Object.entries(colors)) {
        const id = 'fire-' + key;
        const incident = key === 'active' || key === 'recent';
        ids.push(id);
        element(id).parentElement.style.setProperty('--marker', color);
        map.addLayer({id, type: 'circle', source: 'fire', filter: ['==', ['get', 'layer'], key],
            paint: {'circle-color': color, 'circle-radius': incident ? 6 : key === 'modis' ? 4 : 3,
                'circle-stroke-width': incident ? 1.5 : 0.7,
                'circle-stroke-color': incident ? '#fff' : '#643015'}});
    }
    ids.push('fire-names');
    map.addLayer({id: 'fire-names', type: 'symbol', source: 'fire', minzoom: 6,
        filter: ['has', 'name'],
        layout: {'text-field': ['get', 'name'], 'text-size': 13, 'text-max-width': 13,
            'text-variable-anchor': ['left', 'right', 'top', 'bottom'], 'text-radial-offset': 0.85,
            'symbol-sort-key': ['case', ['==', ['get', 'layer'], 'active'], 0, 1]},
        paint: {'text-color': '#50122b', 'text-halo-color': '#fff', 'text-halo-width': 2}});
    map.on('click', ids, event => {
        // A station click belongs to the station picker, even over a fire.
        if (map.getLayer('stations') &&
            map.queryRenderedFeatures(event.point, {layers: ['stations', 'station-labels']}).length) return;
        const feature = event.features[0];
        popup.setLngLat(feature.geometry.coordinates).setText(fireDescription(feature.properties)).addTo(map);
    });

    // Fetch points and polygons independently so a failed perimeter request
    // never suppresses current incident markers or their labels.
    for (const key of Object.keys(fireFeeds(Date.now()))) {
        const perimeter = key === 'perimeters';
        const toggle = element(perimeter ? 'fire-active' : 'fire-' + key);
        function display(rows) {
            if (perimeter) {
                map.getSource('fire-perimeters').setData({type: 'FeatureCollection', features: rows || []});
            } else {
                if (rows) results[key] = rows;
                else delete results[key];
                map.getSource('fire').setData(fireFeatures(results));
            }
        }
        const status = element('fire-' + key + '-status');
        let request, timer;
        async function refresh() {
            const controller = new AbortController();
            request = controller;
            const b = map.getBounds();
            const bounds = [Math.max(-180, b.getWest()), Math.max(-90, b.getSouth()),
                Math.min(180, b.getEast()), Math.min(90, b.getNorth())];
            status.textContent = perimeter ? '' : 'Loading…';
            try {
                const {rows, partial} = await fetchFireData(fireFeeds(Date.now())[key], bounds,
                    controller.signal, map.getZoom());
                if (controller.signal.aborted) return;
                display(rows);
                status.textContent = partial ? 'Partial results · zoom in' : perimeter ? '' : rows.length.toLocaleString();
            } catch (error) {
                if (controller.signal.aborted) return;
                display(null);
                status.textContent = perimeter ? 'Perimeters unavailable' : 'Unavailable';
            }
        }
        function schedule() {
            clearTimeout(timer);
            request?.abort();
            if (!toggle.checked) {
                if (request) display(null);
                request = undefined;
                status.textContent = '';
            } else if (!document.hidden) {
                timer = setTimeout(refresh, 300);
            }
        }
        toggle.addEventListener('change', schedule);
        if (toggle.checked) schedule();
        map.on('moveend', schedule);
        document.addEventListener('visibilitychange', schedule);
        const interval = setInterval(() => { if (toggle.checked) schedule(); }, 15 * 60 * 1000);
        map.once('remove', () => {
            clearInterval(interval);
            clearTimeout(timer);
            request?.abort();
            document.removeEventListener('visibilitychange', schedule);
        });
    }
}
