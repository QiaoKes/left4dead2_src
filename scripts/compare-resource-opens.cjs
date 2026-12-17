'use strict';
// Compare common physical filesystem observations from +fs_warning_level 3.
// The optional x64 TSV contains independent read results across all threads.
const fs = require('node:fs');
const path = require('node:path');

const groups = {
    video: /\.(bik|mov|webm|avi|mp4)$|^media\//,
    audio: /\.(wav|mp3|ogg|vsnd|vcd|vcsnd|snd)$/i,
    particles: /^particles\/|\.pcf$/,
    materials: /^materials\/|\.(vmt|vtf)$/,
    models: /^models\/|\.(mdl|vvd|vtx|ani|phy)$/,
    maps: /^maps\/|\.(bsp|nav|ain)$/,
    scripts: /^(scripts|cfg)\/|\.(nut|cfg)$/,
    ui: /^(resource|vgui)\/|\.(res|ttf|otf|vfont|vfe)$/,
    other: /./
};

function keyOf(request) {
    let key = request.trim().replaceAll('\\', '/').toLowerCase();
    key = key.replace(/^\/\/(?:game|mod|gamebin|platform|bsp|default_write_path|\*)\//, '');
    key = path.posix.normalize(key);
    // Compare logical names across distinct installation roots. Preserve the
    // full winning mount separately in the trace, including addon paths.
    return key.replace(/^.*\.(?:vpk|zip|bsp)\//, '')
        .replace(/^(?:[a-z]:\/|\/)(?:.*?\/)?(?:left4dead2(?:_dlc[123])?|update|hl2|platform)(?:_[a-z]+)?\//, '');
}

function requests(text, physical) {
    const paths = new Map();
    for (const line of text.split(/\r?\n/)) {
        const match = physical
            ? /---FS(?:\[a\])?:\s+open (.+) \(\d+\.\d+\)\s*$/.exec(line)
            : /(?:^|\s)Open\( (.+?) \)\s*$/.exec(line);
        if (!match) continue;
        const key = keyOf(match[1]);
        if (key === 'console.log' || key === '.') continue;
        paths.set(key, (paths.get(key) ?? 0) + 1);
    }
    return paths;
}

function readTrace(text) {
    const lines = text.split(/\r?\n/);
    if (lines.shift() !== 'thread\tresult\tpathID\trequest\tresolved')
        throw Error('Invalid x64 resource trace header');
    const records = new Map();
    let complete = false;
    for (const line of lines) {
        if (!line) continue;
        if (complete) throw Error('Unexpected data after x64 trace end');
        if (line === '# end') {
            complete = true;
            continue;
        }
        const fields = line.split('\t');
        const [thread, status, id, request, winner] = fields;
        if (fields.length !== 5 || !['main', 'worker'].includes(thread) ||
            !['opened', 'miss'].includes(status) || !request || (status === 'miss' && winner))
            throw Error('Malformed x64 resource trace row');
        const key = keyOf(request);
        if (!records.has(key)) records.set(key, { opened: 0, miss: 0, worker: 0, winners: new Set(), pathIDs: new Set() });
        const row = records.get(key);
        ++row[status];
        if (thread === 'worker') ++row.worker;
        if (winner) row.winners.add(winner);
        if (id) row.pathIDs.add(id);
    }
    if (!complete || !records.size) throw Error('Incomplete or empty x64 read trace');
    return records;
}

function compare(x86, x64, trace) {
    const physical = x86.includes('---FS') || x64.includes('---FS');
    const a = requests(x86, physical);
    const b = requests(x64, physical);
    const reads = trace === undefined ? new Map() : readTrace(trace);
    const warnings = [];
    if (!a.size) warnings.push('No x86 file observations');
    if (!b.size) warnings.push('No x64 file observations');
    const comparable = !warnings.length;
    const categories = Object.fromEntries(Object.keys(groups).map(name => [name, {
        x86: 0, x64: 0, shared: 0, x86Only: [], x64Only: [],
        x64Reads: trace === undefined ? null : { opened: 0, onlyMisses: [], mixed: [], workerOnly: 0 }
    }]));
    const rows = [];
    for (const key of [...new Set([...a.keys(), ...b.keys(), ...reads.keys()])].sort()) {
        const category = Object.keys(groups).find(name => groups[name].test(key));
        const group = categories[category];
        if (a.has(key)) ++group.x86;
        if (b.has(key)) ++group.x64;
        if (comparable) {
            if (a.has(key) && b.has(key)) ++group.shared;
            else if (a.has(key)) group.x86Only.push(key);
            else if (b.has(key)) group.x64Only.push(key);
        }
        const row = { key, category, x86: a.get(key) ?? 0, x64: b.get(key) ?? 0 };
        const result = reads.get(key);
        if (result) {
            const summary = group.x64Reads;
            if (result.opened) ++summary.opened;
            if (result.miss) (result.opened ? summary.mixed : summary.onlyMisses).push(key);
            if (result.worker === result.opened + result.miss) ++summary.workerOnly;
            row.reads = { ...result, winners: [...result.winners].sort(), pathIDs: [...result.pathIDs].sort() };
        }
        rows.push(row);
    }
    return {
        comparable, warnings,
        observation: physical ? 'physical opens' : 'main-thread requests',
        scope: 'Console counts include writes. Physical opens exclude internal VPK names. Missing observations do not prove missing assets. Optional x64 reads include workers and early reads. An opened file does not establish decoding, rendering or playback.',
        categories, rows
    };
}

if (require.main === module) {
    const files = process.argv.slice(2);
    const single = files.length === 2 && files[0] === '--trace';
    if (files.length < 2 || files.length > 3)
        throw Error('Usage: node scripts/compare-resource-opens.cjs x86.log x64.log [x64-opens.tsv] | --trace x64-opens.tsv');
    const report = single ? compare('', '', fs.readFileSync(files[1], 'utf8')) :
        compare(...files.map(file => fs.readFileSync(file, 'utf8')));
    if (single) {
        report.observation = 'x64 reads only';
        report.warnings = [];
    }
    console.log(JSON.stringify(report, null, 2));
    if (!report.comparable && !single) process.exitCode = 2;
}
module.exports = { compare };
