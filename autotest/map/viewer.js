// Load the same classic scripts as preview.html. Each test gets its own page
// globals, and no network or timer is available unless the test supplies it.
const {readFileSync} = require('node:fs');
const {join} = require('node:path');
const vm = require('node:vm');

function viewer(scripts, globals = {}) {
    const page = vm.createContext({AbortController, AbortSignal, URLSearchParams, ...globals});
    for (const name of scripts) {
        const filename = join(__dirname, '../../src/gui/map/js', name + '.js');
        vm.runInContext(readFileSync(filename, 'utf8'), page, {filename});
    }
    return page;
}

// Execute one frame or debounced viewport refresh at a time, without sleeps.
function clock() {
    const pending = new Map();
    let id = 0;
    return {
        setTimeout(fn) { pending.set(++id, fn); return id; },
        clearTimeout(key) { pending.delete(key); },
        get size() { return pending.size; },
        async tick() {
            const batch = Array.from(pending.values());
            pending.clear();
            await Promise.all(batch.map(fn => fn()));
        }
    };
}

module.exports = {viewer, clock};
