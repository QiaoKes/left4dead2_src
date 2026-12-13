'use strict';

const { test } = require('node:test');
const assert = require('node:assert/strict');
const { material, decide, indexVpk, fixtureTexture, verifyConcrete } = require('../../scripts/world-pbr.cjs');
const { createHash } = require('node:crypto');
const fs = require('node:fs');
const path = require('node:path');
const { crc32 } = require('node:zlib');

const key = 'materials/tile/floor.vmt';
const texture = 'materials/tile/floor.vtf';
const vmt = 'LightmappedGeneric { "$baseTexture" "Tile\\Floor" $surfaceprop tile }';
const data = fixtureTexture([128, 128, 128]);
const stock = new Map([[key, { source: 'update', data: Buffer.from(vmt) }], [texture, { source: 'base', data }]]);
const inputs = { direct: new Set([key]), embedded: new Set() };

test('direct stock material keeps the original surface and dependencies', () => {
    const row = decide(key, inputs, stock, new Map());
    assert.equal(row.roughness, 0.32);
    assert.equal(row.metallic, 0);
    assert.equal(row.base, 'tile/floor');
    assert.deepEqual(row.dependencies.map(item => item.source), ['update', 'base']);
});

test('VMT or VTF replacement blocks only its matching stock enhancement', () => {
    for (const name of [key, texture]) {
        const mod = new Map([[name, { source: 'skin.vpk' }]]);
        assert.match(decide(key, inputs, stock, mod).skip, /override .*skin.vpk/);
        assert.match(decide(key, { ...inputs, embedded: new Set([name]) }, stock, new Map()).skip, /BSP override/);
    }
    assert.equal(decide(key, inputs, stock, new Map([['other.vtf', {}]])).skip, undefined);
    assert.match(decide(key, { ...inputs, direct: new Set() }, stock, new Map()).skip, /no direct/);
});

test('skip missing, animated, malformed, native and layered inputs', () => {
    assert.match(decide(key, inputs, new Map([[key, stock.get(key)]]), new Map()).skip, /missing/);
    const animated = Buffer.from(data);
    animated.writeUInt16LE(2, 24);
    assert.match(decide(key, inputs, new Map(stock).set(texture, { data: animated }), new Map()).skip, /unsupported/);
    for (const extra of ['$pbrversion 1', '$detail a', '$ssbump 1', '$basetexture duplicated', 'Proxies {}'])
        assert.throws(() => material(vmt.replace('}', extra + ' }')));
    assert.throws(() => material(vmt.replace('Tile', '..')));
    assert.throws(() => material('Patch { include "materials/test.vmt" }'));
});

test('VPK preload plus embedded payload, first source priority and CRC', t => {
    const directory = fs.mkdtempSync(path.join(require('node:os').tmpdir(), 'world-test-'));
    t.after(() => fs.rmSync(directory, { recursive: true }));
    const file = path.join(directory, 'fixture.vpk');
    const header = Buffer.alloc(12);
    header.writeUInt32LE(0x55aa1234);
    header.writeUInt32LE(1, 4);
    const entry = Buffer.alloc(18);
    entry.writeUInt32LE(crc32(data));
    entry.writeUInt16LE(4, 4);
    entry.writeUInt16LE(0x7fff, 6);
    entry.writeUInt32LE(data.length - 4, 12);
    entry.writeUInt16LE(0xffff, 16);
    const tree = Buffer.concat([Buffer.from('vtf\0materials/tile\0floor\0'), entry, data.subarray(0, 4), Buffer.alloc(3)]);
    header.writeUInt32LE(tree.length, 8);
    const bytes = Buffer.concat([header, tree, data.subarray(4)]);
    fs.writeFileSync(file, bytes);
    const index = new Map();
    indexVpk(file, new Set([texture]), index);
    assert.deepEqual(index.get(texture).data, data);
    bytes[bytes.length - 1] ^= 1;
    fs.writeFileSync(file, bytes);
    indexVpk(file, new Set([texture]), index);
    assert.deepEqual(index.get(texture).data, data);
    assert.throws(() => indexVpk(file, new Set([texture]), new Map()), /floor.vtf/);
});

test('courtyard readback enforces identical base bytes, VMT isolation and the local probe', t => {
    const directory = fs.mkdtempSync(path.join(require('node:os').tmpdir(), 'courtyard-test-'));
    t.after(() => fs.rmSync(directory, { recursive: true }));
    const file = path.join(directory, 'fixture.vpk');
    const floor = { key, base: 'tile/floor', probe: 'maps/test/c1' };
    const metadata = { name: texture, uvScale: [2, 2], sha256: createHash('sha256').update(data).digest('hex') };
    const transform = '"$basetexturetransform" "center 0 0 scale 2 2 rotate 0 translate 0 0"';
    const pbr = '"$pbrbasecolor" "tile/floor" "$pbrprobe" "maps/test/c1"';
    function fixture(withPbr) {
        const header = Buffer.alloc(12);
        header.writeUInt32LE(0x55aa1234);
        header.writeUInt32LE(1, 4);
        const tree = [], payload = [];
        const text = Buffer.from('LightmappedGeneric { ' + transform + ' ' + (withPbr ? pbr : '') + ' }');
        for (const [ext, content] of [['vtf', data], ['vmt', text]]) {
            const entry = Buffer.alloc(18);
            entry.writeUInt32LE(crc32(content));
            entry.writeUInt16LE(0x7fff, 6);
            entry.writeUInt32LE(payload.length ? data.length : 0, 8);
            entry.writeUInt32LE(content.length, 12);
            entry.writeUInt16LE(0xffff, 16);
            tree.push(Buffer.from(ext + '\0materials/tile\0floor\0'), entry, Buffer.alloc(2));
            payload.push(content);
        }
        tree.push(Buffer.alloc(1));
        const directoryBytes = Buffer.concat(tree);
        header.writeUInt32LE(directoryBytes.length, 8);
        fs.writeFileSync(file, Buffer.concat([header, directoryBytes, ...payload]));
    }
    fixture(false);
    verifyConcrete(file, floor, metadata, true);
    assert.throws(() => verifyConcrete(file, floor, metadata, false), /variant/);
    assert.throws(() => verifyConcrete(file, floor, { ...metadata, sha256: 'stale' }, true), /SHA-256/);
    assert.throws(() => verifyConcrete(file, floor, { ...metadata, uvScale: [2, 4] }, true), /UV scale/);
    fixture(true);
    verifyConcrete(file, floor, metadata, false);
    assert.throws(() => verifyConcrete(file, floor, metadata, true), /variant/);
    assert.throws(() => verifyConcrete(file, { ...floor, probe: 'other' }, metadata, false), /probe/);
    assert.throws(() => verifyConcrete(file, { ...floor, base: 'other' }, metadata, false), /base/);
});
