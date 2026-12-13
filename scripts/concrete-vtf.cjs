'use strict';

// Offline courtyard textures. VTF 7.2 layout: src/public/vtf/vtf.h,
// src/vtf/vtf.cpp. BGRA8888 maps directly to B8G8R8A8 in dx11_texture.cpp.
const assert = require('node:assert/strict');
const { createHash } = require('node:crypto');
const fs = require('node:fs');
const path = require('node:path');

const headerSize = 80, bgra8888 = 12, srgb = 0x80000;
const hash = bytes => createHash('sha256').update(bytes).digest('hex');
const pixelBytes = size => 4 * (4 * size * size - 1) / 3; // square, power of two, through 1x1
const linear = Float64Array.from({ length: 256 }, (_, i) => {
    const v = i / 255;
    return v <= 0.04045 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4;
});

function encode(v) {
    return Math.round(255 * (v <= 0.0031308 ? 12.92 * v : 1.055 * v ** (1 / 2.4) - 0.055));
}

function header(size, reflectivity, flags = srgb) {
    const h = Buffer.alloc(headerSize);
    h.write('VTF\0');
    h.writeUInt32LE(7, 4);
    h.writeUInt32LE(2, 8);
    h.writeUInt32LE(headerSize, 12);
    h.writeUInt16LE(size, 16);
    h.writeUInt16LE(size, 18);
    h.writeUInt32LE(flags, 20);
    h.writeUInt16LE(1, 24); // one frame
    for (let c = 0; c < 3; ++c) h.writeFloatLE(reflectivity[c], 32 + 4 * c);
    h.writeFloatLE(1, 48);
    h.writeUInt32LE(bgra8888, 52);
    h[56] = Math.log2(size) + 1;
    h.writeInt32LE(-1, 57); // no thumbnail
    h.writeUInt16LE(1, 63);
    return h;
}

function buildVtf(rgb, size) {
    assert(Number.isInteger(size) && size >= 2 && size <= 4096 && !(size & (size - 1)), 'invalid size');
    assert(Buffer.isBuffer(rgb) && rgb.length === 3 * size * size, 'invalid RGB byte count');
    const file = Buffer.alloc(headerSize + pixelBytes(size));
    // Smallest mip is stored first. Keep the master bytes exact and generate
    // lower levels in linear light without feeding rounded RGB8 values back.
    let offset = file.length - 4 * size * size;
    for (let i = 0, j = offset; i < rgb.length; i += 3, j += 4) {
        file[j] = rgb[i + 2];
        file[j + 1] = rgb[i + 1];
        file[j + 2] = rgb[i];
        file[j + 3] = 255;
    }
    let src = rgb;
    for (let w = size / 2; w >= 1; w /= 2) {
        const out = new Float32Array(3 * w * w);
        offset -= 4 * w * w;
        const stride = 6 * w;
        for (let y = 0, p = 0; y < w; ++y) {
            for (let x = 0; x < w; ++x, ++p) {
                for (let c = 0; c < 3; ++c) {
                    const i = 2 * y * stride + 6 * x + c;
                    const a = src[i], b = src[i + 3], d = src[i + stride], e = src[i + stride + 3];
                    const sum = src === rgb ? linear[a] + linear[b] + linear[d] + linear[e] : a + b + d + e;
                    out[3 * p + c] = sum / 4;
                    file[offset + 4 * p + 2 - c] = encode(sum / 4);
                }
                file[offset + 4 * p + 3] = 255;
            }
        }
        src = out;
    }
    assert.equal(offset, headerSize);
    header(size, src).copy(file);
    return file;
}

function validateVtf(file, info, size, masterSha256) {
    assert([1024, 2048, 4096].includes(size), 'unexpected tier');
    assert.equal(file.length, headerSize + pixelBytes(size), 'incomplete mip chain or trailing data');
    assert.equal(info.width, size);
    assert.equal(info.height, size);
    assert.equal(info.format, 'BGRA8888');
    assert.equal(info.colorSpace, 'sRGB');
    assert.equal(info.mips, Math.log2(size) + 1);
    assert.match(masterSha256, /^[0-9a-f]{64}$/i);
    assert.equal(info.masterSha256, masterSha256, 'master digest mismatch');
    const reflectivity = [32, 36, 40].map(i => file.readFloatLE(i));
    assert(reflectivity.every(v => v >= 0 && v <= 1), 'invalid reflectivity');
    assert(file.subarray(0, headerSize).equals(header(size, reflectivity)), 'invalid VTF header');
    assert.equal(hash(file), info.sha256, 'VTF digest mismatch');
}

function exportTiers(dir) {
    const master = JSON.parse(fs.readFileSync(path.join(dir, 'master.json'), 'utf8'));
    assert.equal(master.width, 4096);
    assert.equal(master.height, 4096);
    const { source, license, version, sha256: masterSha256 } = master;
    assert(source && license && version, 'missing master provenance');
    const rgb = fs.readFileSync(path.join(dir, 'master.rgb'));
    assert.equal(hash(rgb), masterSha256, 'master digest mismatch');
    const full = buildVtf(rgb, 4096);
    for (const size of [1024, 2048, 4096]) {
        // VTF stores the smaller tiers as exact prefixes of the image data.
        const data = size === 4096 ? full : Buffer.from(full.subarray(0, headerSize + pixelBytes(size)));
        data.writeUInt16LE(size, 16);
        data.writeUInt16LE(size, 18);
        data[56] = Math.log2(size) + 1;
        const info = { width: size, height: size, format: 'BGRA8888', mips: data[56], colorSpace: 'sRGB',
            sha256: hash(data), masterSha256, source, license, version };
        const stem = path.join(dir, size / 1024 + 'k');
        fs.writeFileSync(stem + '.vtf', data);
        validateVtf(fs.readFileSync(stem + '.vtf'), info, size, masterSha256);
        fs.writeFileSync(stem + '.json', JSON.stringify(info, null, 2) + '\n');
        console.log(stem + '.vtf', info.mips, 'mips', info.sha256);
    }
}

if (require.main === module) exportTiers(path.resolve(__dirname, '../build/perf/concrete'));
module.exports = { buildVtf, validateVtf, exportTiers, header, pixelBytes };
