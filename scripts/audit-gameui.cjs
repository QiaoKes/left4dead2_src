'use strict';
// Read-only PC baseline. This does not simulate addon mounts or run either client.
const fs = require('node:fs');
const { join } = require('node:path');
const { createHash } = require('node:crypto');
const { indexVpk } = require('./vpk-index.cjs');
const [steam, test, ...args] = process.argv.slice(2);
if (!test) throw Error('Usage: node scripts/audit-gameui.cjs <Steam root> <x64 root> [launch flags]');
const dirs = ['update', 'left4dead2_dlc3', 'left4dead2_dlc2', 'left4dead2_dlc1', 'left4dead2', 'hl2'];
const startup = 'media/startupvids.txt';
const ui = 'resource/ui/l4d360ui/';
const traceIndex = args.indexOf('--trace');
const trace = traceIndex < 0 ? null : require('./compare-resource-opens.cjs')
    .compare('', '', fs.readFileSync(args[traceIndex + 1], 'utf8'));
const misses = new Set(trace?.rows.filter(row => !row.reads.opened).map(row => row.key));
const isMenu = k => k === startup || (k.startsWith(ui) && k.endsWith('.res'));
const wanted = { has: k => isMenu(k) || misses.has(k) };

function collect(root) {
    const files = new Map();
    for (const dir of dirs) {
        const archive = join(root, dir, 'pak01_dir.vpk');
        if (fs.existsSync(archive)) indexVpk(archive, wanted, files);
    }
    return files;
}
function loose(root, key) {
    return dirs.map(dir => join(root, dir, key)).find(f => fs.existsSync(f));
}
function digest(file) {
    if (!file) return null;
    const hash = createHash('sha256');
    const fd = fs.openSync(file, 'r');
    try {
        const buf = Buffer.allocUnsafe(1024 * 1024);
        for (let n; (n = fs.readSync(fd, buf));) hash.update(buf.subarray(0, n));
        return hash.digest('hex');
    } finally { fs.closeSync(fd); }
}
const reference = collect(steam);
const candidate = collect(test);
if (!reference.has(startup) || !reference.has(ui + 'genericconfirmation.res'))
    throw Error('Incomplete Steam VPK baseline');
const differences = [], looseCopies = [], review = [];
const matchingMisses = [];
for (const key of misses) {
    if (key.includes(':') || key.startsWith('/') || key.split('/').includes('..')) continue;
    const source = reference.get(key)?.source ?? loose(steam, key);
    if (source) matchingMisses.push({ key, source, testSource: candidate.get(key)?.source ?? loose(test, key) ?? null });
}
const original = fs.readFileSync(join(steam, 'bin/gameui.dll'));
const port = fs.readFileSync(join(test, 'bin64/gameui.dll'));
for (const [key, entry] of reference) {
    if (!isMenu(key)) continue;
    if (!candidate.get(key)?.data.equals(entry.data)) differences.push(key);
    const copy = loose(test, key);
    if (copy) looseCopies.push(copy);
    // Literal differences are leads only. Commands can be forwarded or assembled dynamically.
    const text = entry.data.toString().replace(/\/\/[^\r\n]*/g, '');
    for (const [, field, value] of text.matchAll(/"(ControlName|command)"\s+"([^"]+)"/gi)) {
        if (original.includes(value + '\0') && !port.includes(value + '\0'))
            review.push({ key, field, value });
    }
}
const movies = reference.get(startup).data.toString().match(/media\/[\w.-]+\.bik/gi);
if (!movies?.length) throw Error('Empty startup playlist');
for (let i = 1; i <= 5; ++i) movies.push('media/l4d2_background0' + i + '.bik');
const media = movies.map(key => {
    const a = loose(steam, key), b = loose(test, key);
    return { key, status: !a ? 'missing reference' : !b ? 'missing' :
        digest(a) === digest(b) ? 'equal' : 'different' };
});
function video(root, bin) {
    const launcher = fs.readFileSync(join(root, bin, 'launcher.dll'));
    const avi = join(root, bin, 'valve_avi.dll');
    return { launcherNamesValveAvi: launcher.includes('valve_avi.dll'),
        valveAviPresent: fs.existsSync(avi),
        valveAviNamesVBik001: fs.existsSync(avi) && fs.readFileSync(avi).includes('VBik001') };
}
const log = join(test, 'left4dead2/console.log');
const warnings = fs.existsSync(log) ? [...new Set(fs.readFileSync(log, 'utf8').split(/\r?\n/)
    .filter(line => /couldn't find|failed to load|unknown (command|control)|missing material|error loading/i.test(line)))] : null;
console.log(JSON.stringify({
    vpkEntries: [...reference.keys()].filter(isMenu).length, differences, looseCopies,
    traceCheck: trace && { onlyMisses: misses.size, matchingMisses },
    menuSources: Object.fromEntries(['mainmenu', 'ingamemainmenu', 'genericconfirmation'].map(name =>
        [name, candidate.get(ui + name + '.res')?.source ?? null])),
    media,
    steamVideo: video(steam, 'bin'), x64Video: video(test, 'bin64'),
    suppliedSkipFlags: args.filter(x => /^-(novid|nomenuvid|dev|allowdebug)$/i.test(x)),
    literalReview: review, logWarnings: warnings
}, null, 2));
