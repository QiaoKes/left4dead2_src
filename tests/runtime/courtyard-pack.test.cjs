'use strict';

const { test } = require('node:test');
const assert = require('node:assert/strict');
const { albedoTail } = require('../../scripts/courtyard-pack.cjs');
const { layout } = require('../../scripts/import-pbr.cjs');

function fullChain() {
    const levels = Array.from({ length: 12 }, (_, mip) => Buffer.alloc(Math.max(4, 2048 >> mip) ** 2, mip));
    const header = Buffer.alloc(148);
    for (const [offset, value] of Object.entries({
        0: 0x20534444, 4: 124, 8: 0xa1007, 12: 2048, 16: 2048, 20: 2048 ** 2, 28: 12,
        76: 32, 80: 4, 84: 0x30315844, 108: 0x401008, 128: 99, 132: 3, 140: 1
    })) header.writeUInt32LE(value, Number(offset));
    return Buffer.concat([header, ...levels]);
}

test('1K courtyard comparison copies every lower BC7 mip without re-encoding or mutating the 2K file', () => {
    const source = fullChain(), signature = layout(source, 'albedo');
    const tail = albedoTail(source);
    const { width, height, levels, format } = layout(tail, 'albedo');
    assert.deepEqual([width, height, levels, format], [1024, 1024, 11, 99]);
    assert.deepEqual(tail.subarray(148), source.subarray(148 + 2048 ** 2));
    assert.deepEqual(layout(source, 'albedo'), signature);
});

test('courtyard comparison rejects truncation, wrong color space and a second downgrade', () => {
    const source = fullChain();
    assert.throws(() => albedoTail(source.subarray(0, -16)), /mip length/);
    assert.throws(() => albedoTail(albedoTail(source)), assert.AssertionError);
    source.writeUInt32LE(98, 128);
    assert.throws(() => albedoTail(source), assert.AssertionError);
});

test('BC4 mean uses both palettes and only the finest mip in legacy and DX10 DDS', () => {
    const {meanRoughness} = require('../../scripts/courtyard-pack.cjs');
    for (const legacy of [false,true]) {
        const header = Buffer.from(fullChain().subarray(0, legacy ? 128 : 148));
        for (const [off,v] of [[12,4],[16,4],[20,8],[28,2],[84,legacy ? 0x31495441 : 0x30315844]])
            header.writeUInt32LE(v,off);
        if (!legacy) header.writeUInt32LE(80,128);
        const block = Buffer.alloc(8);
        const image = () => Buffer.concat([header,block,Buffer.alloc(8,255)]);
        block[0]=255;
        for (const offset of [2,5]) block.writeUIntLE(0x492492,offset,3); // All index 2.
        assert.equal(meanRoughness(image()),0.857143);
        block[0]=0; block[1]=255;
        assert.equal(meanRoughness(image()),0.2);
        block.fill(255,2);
        assert.equal(meanRoughness(image()),1);
    }
});

test('anti-sharpening pack may only replace the declared BC7 head levels', () => {
    const { verifySoftTop } = require('../../scripts/courtyard-pack.cjs');
    const base = fullChain(), filtered = Buffer.from(base);
    assert.throws(() => verifySoftTop(base, filtered), /Identical top/);
    filtered[148] ^= 1;
    verifySoftTop(base, filtered);
    assert.throws(() => verifySoftTop(base, filtered, 2), /Identical top/);
    filtered[148 + 2048 ** 2] ^= 1;
    assert.throws(() => verifySoftTop(base, filtered), /Changed lower mips/);
    verifySoftTop(base, filtered, 2);
    filtered[148 + 2048 ** 2 + 1024 ** 2] ^= 1;
    assert.throws(() => verifySoftTop(base, filtered, 2), /Changed lower mips/);
    assert.throws(() => verifySoftTop(base, filtered, 3), assert.AssertionError);
    filtered.writeUInt32LE(98, 128);
    assert.throws(() => verifySoftTop(base, filtered), /Changed header/);
    assert.throws(() => verifySoftTop(base, filtered.subarray(0, -16)), /Invalid chain size/);
});
