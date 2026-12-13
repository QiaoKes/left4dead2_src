'use strict';

// Original, periodic concrete albedo. No game assets or third-party libraries.
// One tile spans two slabs in each direction. All scales are in master texels.
const fs = require('node:fs');
const path = require('node:path');
const crypto = require('node:crypto');
const { crc32, deflateSync } = require('node:zlib');
const assert = require('node:assert/strict');

const SIZE = 4096;
const SEED = 0x19ce8a1;
const digest = data => crypto.createHash('sha256').update(data).digest('hex');

function randomStream(seed) {
    let state = seed >>> 0;
    return () => {
        state ^= state << 13;
        state ^= state >>> 17;
        state ^= state << 5;
        return (state >>> 0) / 4294967296;
    };
}

// The last lattice interval interpolates back to the first sample. Coordinates
// are texel centres so opposite edges are neighbours, not duplicate columns.
function field(size, random, layers) {
    const result = new Float32Array(size * size);
    for (const [count, amplitude] of layers) {
        const grid = Float32Array.from({ length: count * count }, () => (2 * random() - 1) * amplitude);
        const blend = new Float32Array(size);
        const cell = new Uint16Array(size);
        for (let x = 0; x < size; ++x) {
            const coordinate = (x + 0.5) * count / size;
            cell[x] = Math.floor(coordinate);
            const f = coordinate - cell[x];
            blend[x] = f * f * (3 - 2 * f);
        }
        const row = new Float32Array(count + 1);
        for (let y = 0; y < size; ++y) {
            const offset = cell[y] * count;
            const next = (offset + count) % grid.length;
            for (let c = 0; c < count; ++c)
                row[c] = grid[offset + c] * (1 - blend[y]) + grid[next + c] * blend[y];
            row[count] = row[0];
            for (let x = 0; x < size; ++x) {
                const c = cell[x];
                result[y * size + x] += row[c] + (row[c + 1] - row[c]) * blend[x];
            }
        }
    }
    return result;
}

// Overlapping mineral chips, sand and pinholes. Colour variations are
// isotropic: highlights and directional shadows belong to the renderer.
function aggregate(surface, size, random) {
    const mask = size - 1;
    for (const [density, radius, contrast] of [[0.0016, 11, 38], [0.022, 3.9, 49], [0.046, 1.6, 63]]) {
        for (let n = 0; n < size * size * density; ++n) {
            const x = random() * size, y = random() * size;
            const r = radius * (0.25 + 0.75 * random() ** 2);
            const stretch = 1 + random() * 1.1;
            const angle = random() * Math.PI, c = Math.cos(angle) / r, s = Math.sin(angle) / r;
            const change = (random() - 0.55) * 2 * contrast;
            const limit = r + 1;
            for (let py = Math.ceil(y - limit); py <= y + limit; ++py) {
                for (let px = Math.ceil(x - limit); px <= x + limit; ++px) {
                    const a = (px - x) * c + (py - y) * s;
                    const b = ((py - y) * c - (px - x) * s) * stretch;
                    const d = 1 - a * a - b * b + random() * 0.32 - 0.16;
                    if (d > 0) surface[(py & mask) * size + (px & mask)] += change * Math.min(1, d * 2);
                }
            }
        }
    }
}

function makeMaster(size = SIZE, seed = SEED) {
    assert(Number.isInteger(size) && size >= 128 && size <= SIZE && !(size & (size - 1)));
    const random = randomStream(seed);
    const surface = field(size, random, [[3, 16], [7, 18], [16, 12], [33, 12], [73, 10],
        [155, 10], [327, 10], [649, 9], [1297, 8], [2039, 7]].filter(([n]) => n < size));
    const weather = field(size, random, [[5, 1], [17, 0.65], [43, 0.46], [101, 0.31]]);
    const wear = field(size, random, [[29, 0.65], [81, 0.5], [237, 0.44], [751, 0.36]].filter(([n]) => n < size));
    aggregate(surface, size, random);
    const rgb = Buffer.alloc(size * size * 3);
    const byte = v => Math.round(Math.min(255, Math.max(0, v)));
    const half = size / 2;
    const edge = x => Math.min(x % half + 0.5, half - x % half - 0.5) * SIZE / size;
    for (let y = 0, i = 0; y < size; ++y) {
        const dy = edge(y);
        for (let x = 0; x < size; ++x, ++i) {
            const stain = weather[i];
            const grit = random() + random() + random() - 1.5;
            const chip = wear[i] + grit * 0.26;
            const joint = Math.min(edge(x), dy);
            const groove = Math.max(0, Math.min(1, (10 + chip * 5 - joint) / 6));
            const rim = Math.max(0, 1 - Math.abs(joint - 17 - 9 * chip) / 13);
            const dust = Math.max(0, 1 - joint / 100);
            const patch = Math.max(0, stain + chip * 0.42 - 0.51);
            const value = 141 + surface[i] + 16 * grit + 8 * chip - 22 * patch
                - 59 * groove + 11 * rim - 12 * dust;
            const warmth = 1 + stain * 0.28 + chip * 0.17;
            rgb[3 * i] = byte(value + 9 * warmth);
            rgb[3 * i + 1] = byte(value);
            rgb[3 * i + 2] = byte(value - 10 * warmth);
        }
    }
    return rgb;
}

function chunk(name, bytes) {
    const out = Buffer.alloc(12 + bytes.length);
    out.writeUInt32BE(bytes.length);
    out.write(name, 4, 'ascii');
    bytes.copy(out, 8);
    out.writeUInt32BE(crc32(out.subarray(4, -4)), out.length - 4);
    return out;
}

// Lossless preview of the raw RGB master. This is never used for VTF export.
function png(rgb, size) {
    assert.equal(rgb.length, size * size * 3);
    const header = Buffer.alloc(13);
    header.writeUInt32BE(size);
    header.writeUInt32BE(size, 4);
    header[8] = 8;
    header[9] = 2;
    const stride = size * 3;
    const rows = Buffer.alloc((stride + 1) * size);
    for (let y = 0; y < size; ++y)
        rgb.copy(rows, y * (stride + 1) + 1, y * stride, (y + 1) * stride);
    return Buffer.concat([Buffer.from('89504e470d0a1a0a', 'hex'), chunk('IHDR', header),
        chunk('sRGB', Buffer.of(0)), chunk('IDAT', deflateSync(rows, { level: 1 })), chunk('IEND', Buffer.alloc(0))]);
}

if (require.main === module) {
    const dir = path.resolve(__dirname, '../build/perf/concrete');
    fs.mkdirSync(dir, { recursive: true });
    const rgb = makeMaster();
    const metadata = {
        width: SIZE, height: SIZE, format: 'RGB8', colorSpace: 'sRGB', origin: 'top-left',
        source: 'scripts/concrete-master.cjs', license: 'Project original work; no third-party inputs',
        version: 1, seed: SEED, sha256: digest(rgb), generatorSha256: digest(fs.readFileSync(__filename))
    };
    fs.writeFileSync(path.join(dir, 'master.rgb'), rgb);
    fs.writeFileSync(path.join(dir, 'master.json'), JSON.stringify(metadata, null, 2) + '\n');
    console.log(metadata);
    fs.writeFileSync(path.join(dir, 'master.png'), png(rgb, SIZE));
}

module.exports = { makeMaster, png, field, randomStream };
