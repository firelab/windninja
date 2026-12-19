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

function windLegendSvg(rows, unit, recorded) {
    const height = 48 + rows.length * 24 + (recorded ? 19 : 0);
    const items = rows.slice().reverse().map(({color, low, high}, i) => {
        const arrow = 'M0 0H34M25 -5.5L34 0L25 5.5';
        const label = speedRange(low, high, ' – ');
        return `<g transform="translate(16 ${52 + i * 24})">
            <g fill="none" stroke-linecap="round" stroke-linejoin="round">
                <path d="${arrow}" stroke="#132f42" stroke-opacity=".52" stroke-width="4"/>
                <path d="${arrow}" stroke="${color}" stroke-width="2.6"/>
            </g>
            <text x="157" y="4.5" text-anchor="end" font-size="13">${label}</text>
        </g>`;
    });
    return `<svg xmlns="http://www.w3.org/2000/svg" width="188" height="${height}"
        viewBox="0 0 188 ${height}" font-family="DejaVu Sans, sans-serif" fill="#193747">
        <rect width="188" height="${height}" fill="#fff" rx="9"/>
        <text x="14" y="24" font-size="14" font-weight="bold">Wind speed</text>
        ${unit ? `<rect x="126" y="9" width="48" height="20" rx="6" fill="#e0f2f1"/>
        <text x="150" y="23" font-size="11" font-weight="bold" text-anchor="middle" fill="#126678">${unit}</text>` : ''}
        <path d="M14 37H174" stroke="#d9e5e9"/>
        ${items.join('')}
        ${recorded ? `<text x="14" y="${height - 9}" fill="#536e7a" font-size="11">Values recorded in file</text>` : ''}
    </svg>`;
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
        const svg = windLegendSvg(data.rows, unit, data.recorded);
        key.src = 'data:image/svg+xml;charset=utf-8,' + encodeURIComponent(svg);
        key.alt = 'Wind speed ' + unit + ', ' + data.rows.map(row => speedRange(row.low, row.high, ' to ')).join(', ');
    }
    if (key.hidden) original.open = true;
    return !key.hidden || !original.hidden;
}
