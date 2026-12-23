'use strict';

// The writer assigns the first color whose upper threshold includes the speed.
// Repeated thresholds in a quantile scale leave subsequent classes empty.
function legendClasses(metadata) {
    const bands = metadata?.classes;
    if (!Array.isArray(bands) || !bands.length || bands.length > 12) return null;
    const rows = [];
    let low = 0;
    for (const band of bands) {
        if (!Number.isFinite(band?.upper) || band.upper < low ||
            !/^#[0-9a-f]{6}$/i.test(band.color)) return null;
        if (!rows.length || band.upper > low)
            rows.push({color: band.color, low, high: band.upper});
        low = band.upper;
    }
    return rows;
}

// Both archives use the simulation output units. Use the same inclusive
// upper bounds as OutputWriter::_getStyleFromSpeed, including its overflow color.
function applyWindScale(features, rows) {
    const highest = rows[rows.length - 1];
    let aboveScale = false;
    for (const {properties} of features) {
        const band = rows.find(row => properties.speed <= row.high);
        if (!band) aboveScale = true;
        properties.color = (band || highest).color;
    }
    return aboveScale;
}

function speedUnit(unit) {
    switch (unit) {
        case 'mps': case 'm/s': return 'm/s';
        case 'mph': return 'mph';
        case 'kph': case 'km/h': return 'km/h';
        case 'kts': case 'knots': return 'knots';
        default: return '';
    }
}

async function readLegend(zip, field) {
    const entry = zip.file(/_legend\.json$/i)[0];
    if (entry) {
        try {
            const metadata = JSON.parse(await entry.async('string'));
            const rows = legendClasses(metadata);
            if (rows) return {rows, unit: speedUnit(metadata.units)};
        } catch (error) {
            console.warn('Could not read wind speed classes. Using recorded speeds.');
        }
    }

    // Older archives store the precise scale only in the BMP. Show actual
    // values by color and keep the original available for units and cutoffs.
    const byColor = new Map();
    for (const {properties: {color, speed}} of field.features) {
        if (!byColor.has(color)) byColor.set(color, {color, low: speed, high: speed});
        if (byColor.size > 12) break;
        const row = byColor.get(color);
        row.low = Math.min(row.low, speed);
        row.high = Math.max(row.high, speed);
    }
    const rows = byColor.size > 12 ? [] : [...byColor.values()].sort((a, b) => a.low - b.low || a.high - b.high);
    const original = zip.file(/_legend\.bmp$/i)[0];
    return {rows, recorded: true, original: original ? await original.async('blob') : null};
}

function speedRange(low, high, separator) {
    const start = low.toFixed(1);
    const end = high.toFixed(1);
    return start === end ? start : start + separator + end;
}

function windLegendSvg(rows, unit, recorded, dark = false) {
    const height = 32 + rows.length * 20 + (recorded ? 16 : 0);
    // Match decodeWind's head length (37% of the shaft) and angles (±2.5 radians).
    const arrow = 'M0 0H28M19.7 -6.2L28 0L19.7 6.2';
    const items = rows.slice().reverse().map(({color, low, high}, i) => {
        const label = speedRange(low, high, ' – ');
        return `<g transform="translate(10 ${37 + i * 20})">
            <g fill="none" stroke-linecap="round" stroke-linejoin="round">
                <path d="${arrow}" stroke="${dark ? '#ffffff' : '#132f42'}" stroke-opacity=".48" stroke-width="2.1"/>
                <path d="${arrow}" stroke="${color}" stroke-width="1.3"/>
            </g>
            <text x="125" y="4.2" text-anchor="end" font-size="12">${label}</text>
        </g>`;
    });
    return `<svg xmlns="http://www.w3.org/2000/svg" width="144" height="${height}"
        viewBox="0 0 144 ${height}" font-family="DejaVu Sans, sans-serif" fill="${dark ? '#edf5fa' : '#193747'}">
        <rect width="144" height="${height}" fill="${dark ? '#202c35' : '#fff'}" rx="7"/>
        <text x="9" y="18" font-size="12" font-weight="bold">Wind speed</text>
        ${unit ? `<rect x="96" y="5" width="40" height="17" rx="5" fill="${dark ? '#196a7c' : '#e0f2f1'}"/>
        <text x="116" y="17" font-size="10" font-weight="bold" text-anchor="middle" fill="${dark ? '#edf5fa' : '#126678'}">${unit}</text>` : ''}
        <path d="M9 26H135" stroke="${dark ? '#526976' : '#d9e5e9'}"/>
        ${items.join('')}
        ${recorded ? `<text x="9" y="${height - 7}" fill="${dark ? '#bed0da' : '#536e7a'}" font-size="10">Values recorded in file</text>` : ''}
    </svg>`;
}

function updateSpeedKey(data, unit) {
    const svg = windLegendSvg(data.rows, unit, data.recorded, document.documentElement.classList.contains('dark'));
    element('speedKey').src = 'data:image/svg+xml;charset=utf-8,' + encodeURIComponent(svg);
}

function displayLegend(data, unit) {
    const key = element('speedKey');
    const original = element('originalScale');
    const bitmap = element('originalBitmap');
    if (bitmap.src) URL.revokeObjectURL(bitmap.src);
    bitmap.removeAttribute('src');
    original.hidden = !data?.original;
    original.open = false;
    if (data?.original) bitmap.src = URL.createObjectURL(data.original);
    key.hidden = !data?.rows.length;
    key.removeAttribute('src');
    if (!key.hidden) {
        updateSpeedKey(data, unit);
        key.alt = 'Wind speed ' + unit + ', ' + data.rows.map(row => speedRange(row.low, row.high, ' to ')).join(', ');
    }
    if (key.hidden) original.open = true;
    return !key.hidden || !original.hidden;
}
