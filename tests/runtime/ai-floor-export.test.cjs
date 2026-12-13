'use strict';

const { test } = require('node:test');
const assert = require('node:assert/strict');
const { createHash } = require('node:crypto');
const { png } = require('../../scripts/concrete-master.cjs');
const { buildVtf } = require('../../scripts/concrete-vtf.cjs');
const { options, describePng, replaceStockMips, scaledVmt } = require('../../scripts/ai-floor-export.cjs');

test('offline floor tiers and mip policies are explicit, names cannot escape the output root', () => {
    for (const k of [1, 2, 4]) for (const mode of ['stock', 'rebuild']) {
        assert.equal(options(k + 'k', mode, 'trial-1').size, k * 1024);
    }
    assert.throws(() => options('8k', 'stock', 'a'), /1k/);
    assert.throws(() => options('2k', 'auto', 'a'), /stock/);
    for (const invalid of ['', '..', '../other', 'a/b', 'C:\\path', undefined])
        assert.throws(() => options('1k', 'stock', invalid), /name/);
});

test('source dimensions and digest distinguish a resampled tier from model output', () => {
    const image = png(Buffer.alloc(1254 * 1254 * 3), 1254);
    const small = describePng(image, 1024);
    assert.deepEqual([small.width, small.height, small.upscaled], [1254, 1254, false]);
    assert.equal(small.sha256, createHash('sha256').update(image).digest('hex'));
    assert.equal(describePng(image, 2048).upscaled, true);
    assert.equal(describePng(image, 4096).scale, 4096 / 1254);
    assert.throws(() => describePng(image.subarray(8), 1024), /PNG/);
    image.writeUInt32BE(1024, 20);
    assert.throws(() => describePng(image, 1024), /square/);
});

test('preserving ten stock mips never changes generated 1K and 2K levels or header', () => {
    const target = buildVtf(Buffer.alloc(2048 * 2048 * 3, 55), 2048);
    const before = Buffer.from(target);
    const calls = [];
    replaceStockMips(target, size => {
        calls.push(size);
        return Buffer.alloc(4 * size * size, Math.log2(size) + 1);
    });
    assert.deepEqual(calls, [1, 2, 4, 8, 16, 32, 64, 128, 256, 512]);
    assert.deepEqual(target.subarray(0, 80), before.subarray(0, 80));
    let pos = 80;
    for (const size of calls) {
        const end = pos + 4 * size * size;
        assert.equal(target[pos], Math.log2(size) + 1);
        assert.equal(target[end - 1], target[pos]);
        pos = end;
    }
    assert.equal(target.length - pos, 4 * (1024 ** 2 + 2048 ** 2));
    assert(target.subarray(pos).equals(before.subarray(pos)));
    assert.throws(() => replaceStockMips(target, () => Buffer.alloc(1)), /Invalid stock mip/);
});

test('base-only VMT preserves stock fields and compensates 512 px mapping exactly once', () => {
    const text = 'LightmappedGeneric\n{\n$baseTexture "concrete/concrete_floor_02"\n$surfaceprop concrete\n}\n';
    for (const size of [1024, 2048, 4096]) {
        const vmt = scaledVmt(text, size);
        assert(vmt.startsWith(text.split('}')[0]));
        assert(vmt.includes('center 0 0 scale ' + size / 512 + ' ' + size / 512 + ' rotate 0 translate 0 0'));
        assert.doesNotMatch(vmt, /\$pbr/i);
        assert.throws(() => scaledVmt(vmt, size), /unsupported/);
    }
    assert.throws(() => scaledVmt(text.replace('floor_02', 'floor_03'), 1024), /Unexpected stock base/);
});
