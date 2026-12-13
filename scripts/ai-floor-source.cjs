'use strict';

// Offline input for the C1 courtyard trial. Only resolve the stock packages.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const { createHash } = require('node:crypto');
const { execFileSync } = require('node:child_process');
const { indexVpk, material } = require('./world-pbr.cjs');
const repo = path.resolve(__dirname, '..');
const defaultGame = path.join(repo, 'build/windows/x64/release/game');
const hash = data => createHash('sha256').update(data).digest('hex');

function stockFloor(game = defaultGame) {
    const folders = ['update', 'left4dead2_dlc3', 'left4dead2_dlc2', 'left4dead2_dlc1', 'left4dead2'];
    const sources = folders.map(dir => path.resolve(game, dir, 'pak01_dir.vpk'));
    const base = 'concrete/concrete_floor_02';
    const keys = new Set(['materials/' + base + '.vmt', 'materials/' + base + '.vtf']);
    const stock = new Map();
    for (const file of sources) indexVpk(file, keys, stock);
    const dependencies = Array.from(keys, name => {
        const item = stock.get(name);
        assert(item, 'Missing stock ' + name);
        return { name, source: item.source, crc32: item.crc, bytes: item.data.length, sha256: hash(item.data) };
    });
    const [vmt, vtf] = dependencies.map(dep => stock.get(dep.name).data);
    assert.equal(material(vmt.toString('utf8')).base, base, 'Unexpected stock base texture');
    dxt1Mip(vtf, 512);
    return { vtf, vmt, sources, dependencies };
}

// Wrap one original compressed level in a DDS header for FFmpeg. The VTF
// resource directory points to the smallest level, after the thumbnail.
function dxt1Mip(vtf, size) {
    assert(Number.isInteger(size) && size >= 1 && size <= 512 && !(size & (size - 1)), 'Invalid mip size');
    assert(vtf.length >= 80 && vtf.toString('ascii', 0, 4) === 'VTF\0' && vtf.readUInt32LE(4) === 7 &&
        [3, 4, 5].includes(vtf.readUInt32LE(8)) && vtf.readUInt16LE(16) === 512 && vtf.readUInt16LE(18) === 512 &&
        vtf.readUInt16LE(24) === 1 && !(vtf.readUInt32LE(20) & 0x4000) && vtf.readUInt16LE(63) === 1 &&
        vtf.readUInt32LE(52) === 13 && vtf[56] === 10, 'Expected stock 512 square DXT1 with ten levels');
    const header = vtf.readUInt32LE(12), count = vtf.readUInt32LE(68);
    assert(header >= 80 + count * 8 && header <= vtf.length, 'Invalid VTF directory');
    let offset;
    for (let at = 80; at < 80 + count * 8; at += 8) {
        if (vtf.readUInt32LE(at) !== 0x30) continue;
        assert.equal(offset, undefined, 'Duplicate image entry');
        offset = vtf.readUInt32LE(at + 4);
    }
    assert(offset >= header, 'Missing or invalid VTF image offset');
    let blocks;
    for (let n = 1; n <= 512; n *= 2) {
        const length = Math.max(8, n * n / 2);
        assert(offset + length <= vtf.length, 'Truncated VTF image');
        if (n === size) blocks = vtf.subarray(offset, offset + length);
        offset += length;
    }
    const dds = Buffer.alloc(128);
    dds.write('DDS ');
    for (const [at, value] of [[4, 124], [8, 0x81007], [12, size], [16, size], [20, blocks.length],
        [76, 32], [80, 4], [108, 0x1000]]) dds.writeUInt32LE(value, at);
    dds.write('DXT1', 84);
    return Buffer.concat([dds, blocks]);
}

if (require.main === module) {
    const out = path.resolve(process.argv[2] || path.join(repo, 'build/perf/ai-floor-source'));
    const game = path.resolve(process.argv[3] || defaultGame);
    const { vtf, vmt, sources, dependencies } = stockFloor(game);
    const relative = path.relative(game, out);
    assert(relative.startsWith('..' + path.sep) || path.isAbsolute(relative), 'Output must be outside game root');
    fs.mkdirSync(out, { recursive: true });
    const real = path.relative(fs.realpathSync(game), fs.realpathSync(out));
    assert(real.startsWith('..' + path.sep) || path.isAbsolute(real), 'Output resolves inside game root');
    function save(name, data) {
        const file = path.join(out, name);
        if (fs.existsSync(file)) assert(fs.readFileSync(file).equals(data), 'Use a new output directory for changed ' + name);
        else fs.writeFileSync(file, data, { flag: 'wx' });
        return file;
    }
    const dds = save('stock.dds', dxt1Mip(vtf, 512));
    const png = execFileSync('ffmpeg', ['-loglevel', 'error', '-i', dds, '-frames:v', '1',
        '-pix_fmt', 'rgb24', '-c:v', 'png', '-f', 'image2pipe', 'pipe:1']);
    assert(png.length > 24 && png.readUInt32BE(16) === 512 && png.readUInt32BE(20) === 512, 'Missing 512 PNG');
    const manifest = { version: 1, sources, dependencies, image: { name: 'stock.png', width: 512, height: 512,
        sha256: hash(png) } };
    save('stock.vtf', vtf);
    save('stock.vmt', vmt);
    save('stock.png', png);
    save('source.json', Buffer.from(JSON.stringify(manifest, null, 2) + '\n'));
    console.log(path.join(out, 'source.json'), manifest.image.sha256);
}

module.exports = { stockFloor, dxt1Mip };
