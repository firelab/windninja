'use strict';

const stationCharts = [
    {key: 'wind_speed', label: 'Wind speed', unit: 'm/s', color: '#1263bd'},
    {key: 'wind_gust', label: 'Wind gust', unit: 'm/s', color: '#7044ae'},
    {key: 'wind_direction', label: 'Wind direction', unit: '°', max: 360, color: '#156c77'},
    {key: 'relative_humidity', label: 'RH', unit: '%', max: 100, color: '#13804b'},
    {key: 'air_temp', label: 'Temperature', unit: '°C', color: '#bc451c'},
    {key: 'precip_intervals', label: 'Precip per interval', unit: 'mm', color: '#236b98'}
];

const stationDay = 24 * 60 * 60 * 1000;

function stationClock(zone = 'UTC') {
    const utc = time => new Date(time).toISOString().slice(0, 16).replace('T', ' ') + ' UTC';
    let formatter;
    try {
        formatter = new Intl.DateTimeFormat('en-US', {timeZone: zone, hourCycle: 'h23',
            year: 'numeric', month: '2-digit', day: '2-digit', hour: '2-digit', minute: '2-digit',
            timeZoneName: 'short'});
    } catch {
        // Qt and Chromium can ship different time zone databases.
        zone = 'UTC';
    }
    if (!formatter || formatter.resolvedOptions().timeZone === 'UTC')
        return {zone: 'UTC', local: utc, stamp: utc};
    const local = time => {
        const parts = {};
        for (const part of formatter.formatToParts(time)) parts[part.type] = part.value;
        return parts.year + '-' + parts.month + '-' + parts.day + ' ' +
            parts.hour + ':' + parts.minute + ' ' + parts.timeZoneName;
    };
    return {zone, local, utc, stamp: time => local(time) + ' (' + utc(time) + ')'};
}

function stationPoints(observations, chart, end, start = end - stationDay) {
    // Synoptic aligns each sensor array with date_time. Prefer the primary
    // sensor and use another set only if the first has no usable readings.
    const keys = Object.keys(observations).filter(k => k.startsWith(chart.key + '_set_')).sort();
    for (const key of keys) {
        const values = observations[key];
        if (!Array.isArray(values)) continue;
        const points = [];
        values.forEach((value, i) => {
            if (!Number.isFinite(value) || value === -9999) return;
            if (chart.key !== 'air_temp' && value < 0) return;
            if (chart.max && value > chart.max) return;
            const time = Date.parse(observations.date_time?.[i]);
            if (time >= start && time <= end) points.push({time, value});
        });
        if (points.length) return points;
    }
    return [];
}

const stationPlotWidth = 152;
const stationPlotLimit = 4 * stationPlotWidth;

// Keep real readings at their original timestamps, including brief peaks and lows.
function stationPlotPoints(points, start, end) {
    if (points.length <= stationPlotLimit) return points;
    const width = stationPlotWidth;
    const buckets = new Array(width);
    for (const point of points) {
        const index = Math.min(width - 1, Math.floor(width * (point.time - start) / (end - start)));
        const bucket = buckets[index];
        if (!bucket) {
            buckets[index] = {first: point, last: point, low: point, high: point};
            continue;
        }
        if (point.time < bucket.first.time) bucket.first = point;
        if (point.time > bucket.last.time) bucket.last = point;
        if (point.value < bucket.low.value) bucket.low = point;
        if (point.value > bucket.high.value) bucket.high = point;
    }
    return buckets.flatMap(bucket => Array.from(new Set(Object.values(bucket))).sort((a, b) => a.time - b.time));
}

function stationScatter(chart, points, start, end, simulation, clock) {
    const svg = document.createElementNS('http://www.w3.org/2000/svg', 'svg');
    svg.setAttribute('viewBox', '0 0 196 100');
    svg.setAttribute('role', 'img');
    svg.setAttribute('aria-label', chart.label + ' (' + chart.unit + '), ' + points.length + ' readings');
    function draw(tag, attrs, text, parent = svg) {
        const node = document.createElementNS(svg.namespaceURI, tag);
        for (const [name, value] of Object.entries(attrs)) node.setAttribute(name, value);
        if (text != null) node.textContent = text;
        parent.appendChild(node);
        return node;
    }
    draw('text', {x: 4, y: 13, fill: chart.color, 'font-weight': 600}, chart.label + ' (' + chart.unit + ')');
    if (!points.length) {
        draw('text', {x: 98, y: 55, 'text-anchor': 'middle'}, 'No readings');
        return svg;
    }
    const plotted = stationPlotPoints(points, start, end);
    let min = Infinity, max = -Infinity;
    for (const {value} of plotted) {
        min = Math.min(min, value);
        max = Math.max(max, value);
    }
    const low = chart.key === 'air_temp' ? Math.floor(min) - 1 : 0;
    const high = chart.max || Math.max(low + 1, Math.ceil(max));
    for (const [y, label] of [[24, high], [78, low]]) {
        draw('line', {x1: 32, x2: 184, y1: y, y2: y, stroke: '#cedce2'});
        draw('text', {x: 27, y: y + 4, 'text-anchor': 'end'}, label);
    }
    const tick = time => {
        const iso = clock.local(time);
        return end - start >= 2 * stationDay ? iso.slice(5, 10) : iso.slice(11, 16);
    };
    const labels = simulation ? [start, (start + end) / 2, end].map(tick) : ['−24h', '−12h', 'Now'];
    for (const [i, label] of labels.entries()) {
        const x = 32 + 76 * i;
        draw('line', {x1: x, x2: x, y1: 24, y2: 78, stroke: '#e3ebef'});
        draw('text', {x, y: 94, 'text-anchor': i === 2 ? 'end' : 'middle'}, label);
    }
    for (const {time, value} of plotted) {
        const cx = 184 - stationPlotWidth * (end - time) / (end - start);
        const cy = 78 - 54 * (value - low) / (high - low);
        const dot = draw('circle', {cx, cy, r: points.length > 100 ? 1.6 : 2.4, fill: chart.color});
        draw('title', {}, clock.stamp(time) + ' · ' + value + ' ' + chart.unit, dot);
    }
    return svg;
}

function showStationHistory(map, popup, coordinates, station, period, zone) {
    const panel = document.createElement('div');
    panel.className = 'station-history';
    const title = document.createElement('strong');
    title.textContent = [station.name, station.id].filter(Boolean).join(' · ');
    const metadata = document.createElement('div');
    metadata.textContent = [station.state, station.elevation != null ? station.elevation + ' ft' : '',
        station.status].filter(Boolean).join(' · ');
    const message = document.createElement('div');
    message.setAttribute('role', 'status');
    const grid = document.createElement('div');
    grid.className = 'station-charts';
    panel.append(title, metadata, message, grid);
    popup.remove();
    popup.setLngLat(coordinates).setDOMContent(panel).addTo(map);
    const plot = range => {
        choices.remove();
        return loadStationHistory(popup, coordinates, station.id, message, grid, range, stationClock(zone));
    };
    const choices = document.createElement('div');
    if (!period) return plot();
    choices.className = 'station-choices';
    const recent = document.createElement('button');
    recent.textContent = 'Plot last 24 hours';
    recent.onclick = () => plot();
    const simulation = document.createElement('button');
    simulation.textContent = 'Plot simulation period';
    simulation.disabled = !(period.end > period.start);
    simulation.onclick = () => plot(period);
    if (simulation.disabled) message.textContent = 'Check the times in Point Initialization.';
    choices.append(recent, simulation);
    panel.append(choices);
    popup.setLngLat(coordinates);
}

async function loadStationHistory(popup, coordinates, id, message, grid, period, clock) {
    const label = period ? clock.local(period.start) + ' – ' + clock.local(period.end)
        : 'Last 24 hours · ' + clock.zone;
    message.textContent = label + ' · Loading observations…';
    const controller = new AbortController();
    popup.once('close', () => controller.abort());
    let observations;
    try {
        const response = await fetch(stationHistoryUrl(id, period), {signal: controller.signal});
        if (!response.ok) throw new Error();
        const data = await response.json();
        if (controller.signal.aborted) return;
        const code = Number(data.SUMMARY?.RESPONSE_CODE);
        if (code && code !== 1 && code !== 2) throw new Error();
        observations = data.STATION?.[0]?.OBSERVATIONS || {};
    } catch (error) {
        if (!controller.signal.aborted) message.textContent = 'Could not load observations. Click the station to retry.';
        return;
    }
    try {
        const end = period ? period.end : Date.now();
        const start = period ? period.start : end - stationDay;
        let maxReadings = 0;
        const charts = stationCharts.map(chart => {
            const points = stationPoints(observations, chart, end, start);
            maxReadings = Math.max(maxReadings, points.length);
            return stationScatter(chart, points, start, end, period, clock);
        });
        if (!maxReadings) {
            message.textContent = label + ' · No readings.';
            return;
        }
        const detail = maxReadings > stationPlotLimit ? ' · Sampled with highs and lows preserved' : '';
        message.textContent = label + detail + ' · Hover for time and value';
        grid.append(...charts);
        // Recalculate the popup anchor once the charts have a height.
        popup.setLngLat(coordinates);
    } catch (error) {
        message.textContent = 'Observations loaded, but the charts could not be displayed.';
        console.error(error);
    }
}
