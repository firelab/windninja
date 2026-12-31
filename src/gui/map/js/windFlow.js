'use strict';

// Integrate in WindNinja row/column space. The exported grid is generally
// rotated in geographic coordinates. Each complete 2x2 patch supplies its
// own local transform, and missing cells leave holes in the flow.
class FlowGrid {
    constructor(field) {
        this.rows = new Map();
        this.patches = [];
        this.maxSpeed = 0;
        field.features.forEach(({geometry, properties}, index) => {
            const match = /^Cell (\d+),(\d+)$/.exec(field.indices[index]);
            if (!match) return;
            const row = Number(match[1]), col = Number(match[2]);
            const points = geometry.coordinates[0];
            const [x, y] = points[0];
            const [u, v] = points[properties.calm ? 2 : 1];
            const [lon, lat] = field.cellCenter(index);
            const dx = (u - x) * Math.cos(lat * Math.PI / 180), dy = v - y;
            const speed = properties.calm ? 0 : Math.max(0, properties.speed);
            const factor = speed ? speed / Math.hypot(dx, dy) : 0;
            this.maxSpeed = Math.max(this.maxSpeed, speed);
            if (!this.rows.has(row)) this.rows.set(row, new Map());
            this.rows.get(row).set(col, {
                row, col, lon, lat, east: dx * factor, north: dy * factor, color: properties.color
            });
        });
        for (const [row, cells] of this.rows) {
            const above = this.rows.get(row + 1);
            if (!above) continue;
            for (const [col, a] of cells) {
                const b = cells.get(col + 1), c = above.get(col), d = above.get(col + 1);
                if (!b || !c || !d) continue;
                const cos = Math.cos(a.lat * Math.PI / 180);
                const ex = (b.lon - a.lon) * cos, ey = b.lat - a.lat;
                const nx = (c.lon - a.lon) * cos, ny = c.lat - a.lat;
                const det = ex * ny - ey * nx;
                if (!det) continue;
                a.patch = {b, c, d, ex, ey, nx, ny, det};
                if ([a, b, c, d].some(p => p.east || p.north)) this.patches.push(a);
            }
        }
    }

    sample(x, y) {
        const col = Math.floor(x), row = Math.floor(y);
        const a = this.rows.get(row)?.get(col);
        if (!a?.patch) return null;
        const {b, c, d, ex, ey, nx, ny, det} = a.patch;
        const f = x - col, g = y - row;
        const blend = key => (a[key] * (1 - f) + b[key] * f) * (1 - g)
            + (c[key] * (1 - f) + d[key] * f) * g;
        // Interpolate components, never bearings across the 0/360 boundary.
        const east = blend('east'), north = blend('north');
        const nearest = g < 0.5 ? (f < 0.5 ? a : b) : (f < 0.5 ? c : d);
        return {
            lon: blend('lon'), lat: blend('lat'), color: nearest.color,
            dx: (east * ny - north * nx) / det,
            dy: (north * ex - east * ey) / det
        };
    }

    visible(bounds) {
        return this.patches.filter(a => {
            const {b, c, d} = a.patch;
            return Math.min(a.lon, b.lon, c.lon, d.lon) <= bounds.getEast()
                && Math.max(a.lon, b.lon, c.lon, d.lon) >= bounds.getWest()
                && Math.min(a.lat, b.lat, c.lat, d.lat) <= bounds.getNorth()
                && Math.max(a.lat, b.lat, c.lat, d.lat) >= bounds.getSouth();
        });
    }
}

class WindTracer {
    constructor(canvas, map) {
        this.density = 1;
        this.speed = 1;
        this.thickness = 1;
        this.canvas = canvas;
        this.map = map;
        this.ctx = canvas.getContext('2d');
        this.animate = this.animate.bind(this);
        map.on('movestart', () => this.clear());
        map.on('moveend', () => this.restart());
    }

    clear() {
        cancelAnimationFrame(this.frame);
        this.particles = [];
        this.previous = undefined;
        this.ctx.resetTransform();
        this.ctx.clearRect(0, 0, this.canvas.width, this.canvas.height);
    }

    setField(field) {
        this.grid = field ? new FlowGrid(field) : null;
        this.canvas.hidden = !this.grid?.patches.length;
        this.restart();
        return !this.canvas.hidden;
    }

    restart() {
        this.clear();
        this.seeds = this.grid?.visible(this.map.getBounds());
        if (this.seeds?.length) this.frame = requestAnimationFrame(this.animate);
    }

    particleCount(w, h, zoom) {
        const base = Math.max(100, Math.min(600, w * h / 1250));
        const count = Math.min(1800, Math.round(base * 1.45 ** Math.max(0, zoom - 11)));
        return Math.round(count * this.density);
    }

    advance(p, step) {
        // Subdivide faster movement to preserve the 0.45-cell limit on each sample.
        for (let remaining = this.speed; remaining > 0; remaining -= 1) {
            const wind = p.wind;
            if (!wind.dx && !wind.dy) return false;
            const distance = step * Math.cos(wind.lat * Math.PI / 180);
            const scale = Math.min(distance, 0.45 / Math.hypot(wind.dx, wind.dy)) * Math.min(1, remaining);
            p.x += wind.dx * scale;
            p.y += wind.dy * scale;
            p.wind = this.grid.sample(p.x, p.y);
            if (!p.wind) return false;
        }
        return true;
    }

    animate(time) {
        const {canvas, ctx, map, grid, particles, seeds} = this;
        const w = canvas.clientWidth, h = canvas.clientHeight;
        const ratio = Math.min(devicePixelRatio, 2);
        if (canvas.width !== Math.round(w * ratio) || canvas.height !== Math.round(h * ratio)) {
            canvas.width = Math.round(w * ratio);
            canvas.height = Math.round(h * ratio);
        }
        const dt = Math.min(0.04, (time - (this.previous ?? time)) / 1000);
        this.previous = time;
        ctx.setTransform(ratio, 0, 0, ratio, 0, 0);
        ctx.globalCompositeOperation = 'destination-out';
        ctx.fillStyle = `rgba(0,0,0,${1 - Math.exp(-4 * dt)})`;
        ctx.fillRect(0, 0, w, h);
        ctx.globalCompositeOperation = 'source-over';
        const paths = new Map();
        const count = this.particleCount(w, h, map.getZoom());
        if (particles.length > count) particles.length = count;
        // Normalize by field peak because the archive does not specify speed units.
        const step = dt * 120 * 360 / (512 * 2 ** map.getZoom() * grid.maxSpeed);
        for (let i = 0; i < count; i++) {
            const p = particles[i];
            if (!p || p.life <= 0) {
                const a = seeds[Math.floor(Math.random() * seeds.length)];
                const x = a.col + Math.random(), y = a.row + Math.random();
                particles[i] = {x, y, wind: grid.sample(x, y), life: 0.9 + Math.random() * 1.9};
                continue;
            }
            const wind = p.wind;
            if (!this.advance(p, step)) {
                p.life = 0;
                continue;
            }
            const start = map.project([wind.lon, wind.lat]);
            const end = map.project([p.wind.lon, p.wind.lat]);
            if (!paths.has(wind.color)) paths.set(wind.color, new Path2D());
            const path = paths.get(wind.color);
            path.moveTo(start.x, start.y);
            path.lineTo(end.x, end.y);
            p.life -= dt;
        }
        ctx.lineCap = 'round';
        ctx.lineWidth = 2.7 * this.thickness;
        ctx.strokeStyle = '#142d3c9c';
        for (const path of paths.values()) ctx.stroke(path);
        ctx.lineWidth = 1.5 * this.thickness;
        for (const [color, path] of paths) {
            ctx.strokeStyle = color;
            ctx.stroke(path);
        }
        this.frame = requestAnimationFrame(this.animate);
    }
}

if (typeof module !== 'undefined') module.exports = {FlowGrid, WindTracer};
