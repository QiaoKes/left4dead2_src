'use strict';

const { test } = require('node:test');
const assert = require('node:assert/strict');
const { createHash } = require('node:crypto');
const { buildVtf, validateVtf } = require('../../scripts/concrete-vtf.cjs');

test('VTF 7.2 retains RGB orientation and filters in linear light, smallest level first', () => {
    const file = buildVtf(Buffer.from([255, 0, 0, 0, 255, 0, 0, 0, 255, 255, 255, 255]), 2);
    assert.equal(file.length, 80 + 4 + 16);
    assert.equal(file.toString('ascii', 0, 4), 'VTF\0');
    assert.deepEqual([4, 8, 12, 20, 52, 57].map(i => file.readInt32LE(i)), [7, 2, 80, 0x80000, 12, -1]);
    assert.deepEqual([16, 18, 24, 63].map(i => file.readUInt16LE(i)), [2, 2, 1, 1]);
    assert.equal(file[56], 2);
    assert.deepEqual([32, 36, 40].map(i => file.readFloatLE(i)), [0.5, 0.5, 0.5]);
    assert.deepEqual([...file.subarray(80)], [188, 188, 188, 255,
        0, 0, 255, 255, 0, 255, 0, 255, 255, 0, 0, 255, 255, 255, 255, 255]);
});

test('all mip levels retain a constant color, invalid RGB inputs fail', () => {
    const file = buildVtf(Buffer.alloc(48).fill(Buffer.from([3, 74, 222])), 4);
    assert.equal(file[56], 3);
    assert.deepEqual(file.subarray(80), Buffer.alloc(4 * (16 + 4 + 1)).fill(Buffer.from([222, 74, 3, 255])));
    assert.throws(() => buildVtf(Buffer.alloc(27), 3), /size/);
    assert.throws(() => buildVtf(Buffer.alloc(47), 4), /byte count/);
});

test('courtyard validation rejects mismatched tier, provenance, mip layout and image damage', () => {
    const data = buildVtf(Buffer.alloc(3 * 1024 * 1024), 1024);
    const master = 'a'.repeat(64);
    const info = { width: 1024, height: 1024, mips: 11, format: 'BGRA8888', colorSpace: 'sRGB',
        masterSha256: master, sha256: createHash('sha256').update(data).digest('hex') };
    validateVtf(data, info, 1024, master);
    assert.throws(() => validateVtf(data, info, 2048, master), /mip chain/);
    assert.throws(() => validateVtf(data, info, 1024, 'b'.repeat(64)), /master digest/);
    assert.throws(() => validateVtf(data.subarray(0, -4), info, 1024, master), /mip chain/);
    data[56]--;
    assert.throws(() => validateVtf(data, info, 1024, master), /header/);
    data[56]++;
    data[80]++;
    assert.throws(() => validateVtf(data, info, 1024, master), /VTF digest/);
});
