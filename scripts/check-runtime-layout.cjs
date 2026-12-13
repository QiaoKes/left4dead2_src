'use strict';
// Read-only preflight of the isolated build. No files from a user's game tree
// are enumerated or copied, and no DLLs need to be loaded to check their ABI.
const fs = require('node:fs');
const path = require('node:path');
const {createHash} = require('node:crypto');

function checkPE(image, name) {
    const pe = image.length >= 64 ? image.readUInt32LE(60) : 0;
    if (pe < 64 || pe + 26 > image.length || image.readUInt16LE(0) !== 0x5a4d ||
        image.readUInt32LE(pe) !== 0x4550 || image.readUInt16LE(pe + 4) !== 0x8664 ||
        image.readUInt16LE(pe + 24) !== 0x20b || image.readUInt16LE(pe + 20) < 112 ||
        pe + 24 + image.readUInt16LE(pe + 20) > image.length ||
        Boolean(image.readUInt16LE(pe + 22) & 0x2000) !== name.endsWith('.dll'))
        throw Error('Invalid x64 PE header or image type: ' + name);
}

function checkLayout(manifest, read) {
    const {version, directories, staging, files} = manifest;
    if (version !== 1 || !Array.isArray(files) || directories?.EngineBin !== 'bin64' ||
        directories?.GameBin !== 'left4dead2/bin64' || staging?.EngineBin !== 'bin' ||
        staging?.GameBin !== 'left4dead2/bin') throw Error('Unexpected runtime layout');
    const gameModules = new Set(['client.dll', 'server.dll', 'matchmaking.dll']);
    const required = new Set(['left4dead2.exe', 'launcher.dll', 'engine.dll', 'tier0.dll',
        'vstdlib.dll', 'steam_api64.dll', 'filesystem_stdio.dll', 'shaderapidx11.dll', ...gameModules]);
    const seen = new Set();
    let bytes = 0;
    for (const row of files) {
        const name = path.posix.basename(row.path);
        const key = name.toLowerCase();
        const role = gameModules.has(key) ? 'GameBin' : 'EngineBin';
        const entry = row.path === 'left4dead2.exe';
        if (!entry && (!/^[a-z0-9_]+\.dll$/i.test(name) || row.path !== directories[role] + '/' + name))
            throw Error('Unexpected runtime destination: ' + row.path);
        if (seen.has(key)) throw Error('Duplicate runtime module: ' + name);
        seen.add(key);
        required.delete(key);
        const data = read(entry ? name : staging[role] + '/' + name);
        if (data.length !== row.bytes || createHash('sha256').update(data).digest('hex') !== row.sha256)
            throw Error('Staged bytes differ: ' + row.path);
        checkPE(data, key);
        bytes += data.length;
    }
    if (required.size) throw Error('Missing runtime modules: ' + [...required].join(', '));
    return {files: seen.size, bytes};
}

if (require.main === module) {
    const mode = process.argv[2] || 'release';
    if (!['release', 'debug'].includes(mode)) throw Error('Expected release or debug');
    const root = path.resolve(__dirname, '../build/windows/x64', mode);
    const manifest = JSON.parse(fs.readFileSync(path.join(root, 'runtime-layout.json'), 'utf8'));
    console.log(checkLayout(manifest, relative => fs.readFileSync(path.join(root, 'game', relative))));
}
module.exports = {checkLayout, checkPE};
