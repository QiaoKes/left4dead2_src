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

function checkShaderPack(data) {
    if (data.length < 64 || data.toString('latin1',0,8) !== 'L4D2SM5\0' || data.readUInt32LE(8) !== 1)
        throw Error('Invalid SM5 header');
    const sizes = [12,16,20,24,28].map(offset => data.readUInt32LE(offset));
    const [names, keys, unique, blocks, payload] = sizes;
    if (sizes.includes(0) || unique > keys || blocks > unique ||
        64+names+keys*16+unique*12+blocks*8+payload !== data.length ||
        !createHash('sha256').update(data.subarray(0,32)).update(data.subarray(64)).digest().equals(data.subarray(32,64)))
        throw Error('Invalid SM5 index or digest');
}

function checkLayout(manifest, read) {
    const {version, directories, staging, files} = manifest;
    if (version !== 1 || !Array.isArray(files) || directories?.EngineBin !== 'bin64' ||
        directories?.GameBin !== 'left4dead2/bin64' || staging?.EngineBin !== 'bin' ||
        staging?.GameBin !== 'left4dead2/bin') throw Error('Unexpected runtime layout');
    const gameModules = new Set(['client.dll', 'server.dll', 'matchmaking.dll']);
    const video = ['avformat-62.dll', 'avcodec-62.dll', 'avutil-60.dll', 'swscale-9.dll', 'swresample-6.dll'];
    const required = new Set([...video, 'valve_avi.dll', 'ffmpeg-lgpl.txt', 'left4dead2.exe', 'launcher.dll', 'engine.dll', 'tier0.dll',
        'vstdlib.dll', 'steam_api64.dll', 'filesystem_stdio.dll', 'shaderapidx11.dll', 'dx11_sm5.bin', ...gameModules]);
    const feedback = new Set(['headhit.wav','headkill.wav','special.wav','specialhead.wav','name.txt','GVHBOX-MIT.txt',
        ...Array.from({length:8}, (_,i) => 'hit' + (i+1) + '.wav')]);
    const seen = new Set();
    let bytes = 0;
    for (const row of files) {
        const name = path.posix.basename(row.path);
        const key = name.toLowerCase();
        const role = gameModules.has(key) ? 'GameBin' : 'EngineBin';
        const entry = row.path === 'left4dead2.exe';
        const pack = row.path === 'bin64/shaders/dx11_sm5.bin';
        const notice = row.path === 'bin64/FFmpeg-LGPL.txt';
        const cue = row.path === 'left4dead2/sound/reborn/loud/gvhbox/' + name && feedback.has(name);
        const dll = video.includes(name) || /^[a-z0-9_]+\.dll$/i.test(name);
        if (!cue && !pack && !entry && !notice && (!dll || row.path !== directories[role] + '/' + name))
            throw Error('Unexpected runtime destination: ' + row.path);
        if (seen.has(key)) throw Error('Duplicate runtime module: ' + name);
        seen.add(key);
        required.delete(key);
        const data = read(cue ? row.path : pack ? 'bin/shaders/dx11_sm5.bin' : entry ? name : staging[role] + '/' + name);
        if (data.length !== row.bytes || createHash('sha256').update(data).digest('hex') !== row.sha256)
            throw Error('Staged bytes differ: ' + row.path);
        if (cue) {
            if (name.endsWith('.wav')) {
                if (data.toString('ascii',0,4)!=='RIFF' || data.toString('ascii',8,12)!=='WAVE')
                    throw Error('Invalid feedback audio: ' + name);
            } else if (name==='name.txt') {
                if (data.toString().trim()!=='GVHBOX') throw Error('Invalid feedback pack name');
            } else if (!data.includes('Copyright (c) 2026 GVHBOX') || !data.includes('MIT License')) {
                throw Error('Missing feedback license');
            }
        } else if (pack) checkShaderPack(data);
        else if (notice) {
            if (!data.includes('GNU LESSER GENERAL PUBLIC LICENSE')) throw Error('Missing LGPL text');
        } else checkPE(data, key);
        bytes += data.length;
    }
    const included = [...feedback].filter(name => seen.has(name.toLowerCase())).length;
    if (included && included!==feedback.size) throw Error('Incomplete feedback audio or license');
    if (required.size) throw Error('Missing runtime modules: ' + [...required].join(', '));
    return {files: seen.size, bytes};
}

function profileDirectory(profile) {
    if (!['dev','release','debug','performance','diagnostics','tests','tests-debug'].includes(profile))
        throw Error('Unknown build profile');
    return path.resolve(__dirname, '../build/profiles', profile, 'windows/x64',
        profile.endsWith('debug') ? 'debug' : 'release');
}

function checkReceipt(manifest, receipt, profile) {
    if (receipt.state !== 'verified' || receipt.profile !== profile ||
        !manifest.invocation || receipt.invocation !== manifest.invocation)
        throw Error('Incomplete or stale '+profile+' build. Run build.ps1 again.');
}

if (require.main === module) {
    const profile = process.argv[2] || 'release';
    const root = profileDirectory(profile);
    const manifest = JSON.parse(fs.readFileSync(path.join(root, 'runtime-layout.json'), 'utf8'));
    if (process.argv[3] === '--ready')
        checkReceipt(manifest, JSON.parse(fs.readFileSync(path.join(root,'build-info.json'))), profile);
    if (manifest.files.some(f => f.path === 'bin64/client_tracy.dll') !== (profile === 'diagnostics'))
        throw Error('Tracy runtime does not match profile');
    console.log(checkLayout(manifest, relative => fs.readFileSync(path.join(root, 'game', relative))));
}
module.exports = {checkLayout, checkPE, profileDirectory, checkReceipt};
