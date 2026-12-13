'use strict';
const { test } = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const os = require('node:os');
const { crc32 } = require('node:zlib');
const { inspect } = require('../../scripts/inspect-vpk.cjs');

function fixture(t) {
    const root = fs.mkdtempSync(path.join(os.tmpdir(), 'inspect-vpk-'));
    t.after(() => fs.rmSync(root, { recursive: true }));
    return (name, ext, checksum, magic, version) => {
        const file = path.join(root, name + '.vpk');
        const data = Buffer.alloc(80);
        data.write(magic);
        data.writeUInt32LE(version, magic ? 4 : 0);
        data.writeUInt32LE(checksum, magic ? 8 : 16);
        const record = Buffer.alloc(18);
        record.writeUInt32LE(crc32(data));
        record.writeUInt16LE(0x7fff, 6);
        record.writeUInt32LE(data.length, 12);
        record.writeUInt16LE(0xffff, 16);
        const stem = ext === 'vtx' ? 'chair.dx90' : 'chair';
        const tree = Buffer.concat([Buffer.from(ext+'\0models\0'+stem+'\0'), record, Buffer.alloc(3)]);
        const head = Buffer.alloc(12);
        head.writeUInt32LE(0x55aa1234);
        head.writeUInt32LE(1, 4);
        head.writeUInt32LE(tree.length, 8);
        fs.writeFileSync(file, Buffer.concat([head, tree, data]));
        return file;
    };
}

test('independent companion overrides are checked in supplied order', t => {
    const make = fixture(t);
    const model = make('stock', 'mdl', 42, 'IDST', 49);
    const mesh = make('mesh', 'vvd', 42, 'IDSV', 4);
    const indices = make('indices', 'vtx', 42, '', 7);
    const other = make('other', 'mdl', 43, 'IDST', 49);
    const key = 'MODELS\\chair.MDL';
    assert.equal(inspect(key, [model, mesh, indices]).modelChecksums, 'match');
    const conflict = inspect(key, [other, model, mesh, indices]);
    assert.equal(conflict.modelChecksums, 'mismatch');
    assert.equal(conflict.rows[0].winner, other);
    assert.equal(conflict.rows[0].candidates[1].sameAsFirst, false);
    assert.equal(inspect(key, [model, other, mesh, indices]).modelChecksums, 'match');
    assert.equal(inspect(key, [model, mesh]).rows[2].status, 'absent_in_supplied_vpks');
    const unsupported = make('legacy', 'mdl', 42, 'IDST', 48);
    assert.equal(inspect(key, [unsupported, mesh, indices]).modelChecksums, 'unknown');
});

test('do not promote a lower candidate if a higher archive has a CRC failure', t => {
    const make = fixture(t);
    const a = make('a', 'vtf', 1, '', 1);
    const b = make('b', 'vtf', 1, '', 1);
    const key = 'models/Chair.vtf';
    assert.equal(inspect(key, [a,b]).rows[0].candidates[1].sameAsFirst, true);
    const bad = fs.readFileSync(a);
    bad[bad.length - 1] ^= 1;
    fs.writeFileSync(a, bad);
    const report = inspect(key, [a,b]);
    assert.equal(report.issues[0].archive, a);
    assert.equal(report.rows[0].status, 'unknown');
    assert.equal(report.rows[0].winner, undefined);
    assert.equal(inspect(key, [b,a]).rows[0].winner, b);
    assert.deepEqual(fs.readFileSync(a), bad);
});
