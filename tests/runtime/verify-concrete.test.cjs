'use strict';

const { test } = require('node:test');
const assert = require('node:assert/strict');
const { createHash } = require('node:crypto');
const fs = require('node:fs');
const path = require('node:path');
const { buildVtf } = require('../../scripts/concrete-vtf.cjs');
const { checkTier, checkMaterial, readFixture } = require('../../scripts/verify-concrete.cjs');

test('tier audit rejects incomplete chains, wrong digests, wrong sizes and stale rehashed pixels', () => {
    const hash = data => createHash('sha256').update(data).digest('hex');
    const rgb = Buffer.alloc(1024 * 1024 * 3, 96);
    const bytes = buildVtf(rgb, 1024);
    const master = { source: 'test', version: 1, license: 'test', sha256: hash(rgb) };
    const info = { ...master, width: 1024, height: 1024, mips: 11, colorSpace: 'sRGB',
        format: 'BGRA8888', masterSha256: master.sha256, sha256: hash(bytes) };
    const check = (data, meta = info, size = 1024) => checkTier(data, meta, size, master, bytes);
    check(bytes);
    assert.throws(() => check(bytes.subarray(0, -4)), /mip chain/);
    assert.throws(() => check(bytes, { ...info, masterSha256: 'wrong' }), /master digest/);
    assert.throws(() => check(bytes, { ...info, sha256: 'wrong' }), /VTF digest/);
    assert.throws(() => check(bytes, info, 2048), /mip chain/);
    assert.throws(() => check(bytes, { ...info, source: 'other' }), /source/);
    const stale = Buffer.from(bytes);
    stale[80] ^= 1;
    assert.throws(() => check(stale, { ...info, sha256: hash(stale) }), /pixels differ/);
});

test('only the reviewed courtyard parameters and local probe may be added', () => {
    const header = 'LightmappedGeneric { $basetexture concrete/concrete_floor_02 $surfaceprop concrete ' +
        '"$basetexturetransform" "center 0 0 scale 8 8 rotate 0 translate 0 0" ';
    const check = text => checkMaterial(text, true, [8, 8]);
    const vmt = header +
        '"$pbrversion" "1" "$pbrbasecolor" "concrete/concrete_floor_02" "$pbrroughness" "0.68" ' +
        '"$pbrmetallic" "0" "$pbrprobe" "maps/c1m2_streets/c2432_5120_489" }';
    check(vmt);
    checkMaterial(header + '}', false, [8, 8]);
    assert.throws(() => checkMaterial(vmt, false, [8, 8]));
    assert.throws(() => checkMaterial(header + '}', false, [4, 4]), /UV scale/);
    assert.throws(() => check(vmt.replace('scale 8 8', 'scale 4 8')), /UV scale/);
    assert.throws(() => check(vmt.replace('}', '$detail other/source }')), /unsupported/);
    assert.throws(() => check(vmt.replace('}', '"$pbrversion" "0" }')), /duplicate/);
    assert.throws(() => check(vmt.replace('c2432', 'c1111')));
});

test('an unlisted VPK entry or duplicate override fails even before reading its payload', t => {
    const temp = fs.mkdtempSync(path.join(require('node:os').tmpdir(), 'verify-world-'));
    t.after(() => fs.rmSync(temp, { recursive: true }));
    const file = path.join(temp, 'fixture.vpk');
    const header = Buffer.alloc(12);
    header.writeUInt32LE(0x55aa1234);
    header.writeUInt32LE(1, 4);
    const entry = Buffer.alloc(18);
    entry.writeUInt16LE(0x7fff, 6);
    entry.writeUInt16LE(0xffff, 16);
    for (const name of ['other', 'concrete_floor_02']) {
        const tree = Buffer.concat([Buffer.from('vtf\0materials/concrete\0concrete_floor_02\0'), entry,
            Buffer.from(name + '\0'), entry, Buffer.alloc(3)]);
        header.writeUInt32LE(tree.length, 8);
        fs.writeFileSync(file, Buffer.concat([header, tree]));
        assert.throws(() => readFixture(file, false), /unexpected or duplicate/);
    }
});
