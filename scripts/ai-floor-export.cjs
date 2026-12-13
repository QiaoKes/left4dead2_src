'use strict';

// Offline, local courtyard experiments only. Each run has its own read-only add-on root.
// node scripts/ai-floor-export.cjs model.png 2k stock courtyard-v1
const assert = require('node:assert/strict');
const { execFileSync } = require('node:child_process');
const { createHash } = require('node:crypto');
const fs = require('node:fs');
const path = require('node:path');
const { stockFloor, dxt1Mip } = require('./ai-floor-source.cjs');
const { buildVtf, validateVtf } = require('./concrete-vtf.cjs');
const { material, verifyConcrete } = require('./world-pbr.cjs');
const repo = path.resolve(__dirname, '..');
const perf = path.join(repo, 'build/perf');
const base = 'concrete/concrete_floor_02';
const key = 'materials/' + base + '.vmt';
const hash = bytes => createHash('sha256').update(bytes).digest('hex');

function options(tier, mode, name) {
    assert(['1k', '2k', '4k'].includes(tier), 'Expected 1k, 2k or 4k');
    assert(['stock', 'rebuild'].includes(mode), 'Expected stock or rebuild');
    assert(typeof name === 'string' && /^[a-z0-9][a-z0-9_-]{0,63}$/i.test(name), 'Invalid run name');
    return { size: 1024 * Number(tier[0]), mode, name };
}

function describePng(png, size) {
    assert(png.length >= 33 && png.subarray(0, 16).equals(Buffer.from('89504e470d0a1a0a0000000d49484452', 'hex')),
        'Expected PNG with IHDR');
    const width = png.readUInt32BE(16), height = png.readUInt32BE(20);
    assert(width === height && width > 0 && width <= 8192, 'Expected square PNG up to 8192');
    assert(png[24] === 8 && [2, 6].includes(png[25]), 'Expected 8-bit RGB or RGBA PNG');
    return { width, height, sha256: hash(png), upscaled: width < size, scale: size / width };
}

function decode(file, args, bytes) {
    const pixels = execFileSync('ffmpeg', ['-v', 'error', '-xerror', '-nostdin', '-i', file,
        '-frames:v', '1', ...args, '-f', 'rawvideo', 'pipe:1'], { maxBuffer: bytes + 65536, windowsHide: true });
    assert.equal(pixels.length, bytes, 'Unexpected decoded byte count');
    return pixels;
}

function readRgb(file, size) {
    const pixels = decode(file, ['-vf', 'scale=' + size + ':' + size + ':flags=lanczos',
        '-pix_fmt', 'rgba'], 4 * size * size);
    const rgb = Buffer.alloc(3 * size * size);
    for (let i = 0, j = 0; i < pixels.length; i += 4) {
        if (pixels[i + 3] !== 255) throw Error('Expected opaque courtyard albedo');
        rgb[j++] = pixels[i];
        rgb[j++] = pixels[i + 1];
        rgb[j++] = pixels[i + 2];
    }
    return rgb;
}

function replaceStockMips(vtf, decodeLevel) {
    // Both chains are stored smallest level first. Leave every level above 512 untouched.
    assert.equal(vtf.readUInt32LE(52), 12, 'Expected BGRA8888');
    assert(vtf.readUInt16LE(16) >= 1024, 'Missing model top level');
    let offset = vtf.readUInt32LE(12);
    for (let size = 1; size <= 512; size *= 2) {
        const pixels = decodeLevel(size);
        assert.equal(pixels.length, size * size * 4, 'Invalid stock mip');
        assert.equal(pixels.copy(vtf, offset), pixels.length, 'Truncated target');
        offset += pixels.length;
    }
}

function scaledVmt(text, size) {
    assert.equal(material(text).base, base, 'Unexpected stock base');
    const scale = size / 512;
    return text.trimEnd().slice(0, -1).trimEnd() + '\n    "$basetexturetransform" "center 0 0 scale ' +
        scale + ' ' + scale + ' rotate 0 translate 0 0"\n}\n';
}

function exportFloor(input, tier, mode, name) {
    const { size } = options(tier, mode, name);
    const png = fs.readFileSync(input);
    const model = describePng(png, size);
    const original = stockFloor();
    const root = path.join(perf, 'ai-floor-export');
    const out = path.join(root, name);
    const fixture = 'ai-floor-export-' + name;
    const stage = path.join(out, 'source');
    const mount = path.join(out, 'mount');
    for (const dir of [path.join(repo, 'build'), perf, root]) {
        if (!fs.existsSync(dir)) fs.mkdirSync(dir);
        assert(!fs.lstatSync(dir).isSymbolicLink(), 'Refusing linked output directory ' + dir);
    }
    assert(!fs.existsSync(path.join(perf, 'fixtures', fixture)), 'Fixture already exists. Choose a new run name.');
    fs.mkdirSync(out); // Never silently replace a previous comparison.
    const snapshot = path.join(out, 'model.png');
    fs.writeFileSync(snapshot, png);
    const data = buildVtf(readRgb(snapshot, size), size);
    if (mode === 'stock') {
        const dds = path.join(out, 'level.dds');
        replaceStockMips(data, level => {
            fs.writeFileSync(dds, dxt1Mip(original.vtf, level));
            return decode(dds, ['-pix_fmt', 'bgra'], 4 * level * level);
        });
        fs.unlinkSync(dds);
    }
    const texture = { name: 'materials/' + base + '.vtf', width: size, height: size,
        uvScale: [size / 512, size / 512], format: 'BGRA8888', colorSpace: 'sRGB',
        mips: Math.log2(size) + 1, masterSha256: model.sha256, sha256: hash(data) };
    validateVtf(data, texture, size, model.sha256);
    fs.mkdirSync(path.dirname(path.join(stage, key)), { recursive: true });
    fs.writeFileSync(path.join(stage, key), scaledVmt(original.vmt.toString('utf8'), size));
    fs.writeFileSync(path.join(stage, texture.name), data);
    execFileSync('pwsh', ['-NoProfile', '-File', path.join(repo, 'tests/runtime/new-fixture-vpk.ps1'),
        '-Name', fixture, '-Source', stage], { windowsHide: true });
    const archive = path.join(mount, 'addons', 'floor.vpk');
    fs.mkdirSync(path.dirname(archive), { recursive: true });
    fs.copyFileSync(path.join(perf, 'fixtures', fixture, 'pak01_dir.vpk'), archive);
    verifyConcrete(archive, { key, base }, texture, true);
    const manifest = { version: 1, map: 'c1m2_streets', name, tier, mode, model, texture,
        source: path.resolve(input), dependencies: original.dependencies, sha256: hash(fs.readFileSync(archive)),
        stockMipMax: mode === 'stock' ? 512 : null, localTestOnly: true };
    fs.writeFileSync(path.join(out, 'manifest.json'), JSON.stringify(manifest, null, 2) + '\n');
    fs.writeFileSync(path.join(mount, 'addonlist.txt'), '"AddonList" { "floor.vpk" "1" }\n');
    if (model.upscaled) console.warn('Resampled from ' + model.width + ' px. This is not native ' + tier + '.');
    console.log('ReferenceRoot: ' + mount);
}

if (require.main === module) {
    assert.equal(process.argv.length, 6, 'Usage: node scripts/ai-floor-export.cjs <png> <1k|2k|4k> <stock|rebuild> <name>');
    exportFloor(...process.argv.slice(2));
}
module.exports = { options, describePng, replaceStockMips, scaledVmt };
