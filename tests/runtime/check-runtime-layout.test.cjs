'use strict';
const {test} = require('node:test');
const assert = require('node:assert/strict');
const {createHash} = require('node:crypto');
const {checkLayout} = require('../../scripts/check-runtime-layout.cjs');

function fixture() {
    const manifest = {version: 1, directories: {EngineBin: 'bin64', GameBin: 'left4dead2/bin64'},
        staging: {EngineBin: 'bin', GameBin: 'left4dead2/bin'}, files: []};
    const data = new Map();
    const digest = image => createHash('sha256').update(image).digest('hex');
    for (const file of ['left4dead2.exe', 'bin64/launcher.dll', 'bin64/engine.dll', 'bin64/tier0.dll',
        'bin64/vstdlib.dll', 'bin64/steam_api64.dll', 'bin64/filesystem_stdio.dll', 'bin64/shaderapidx11.dll',
        'left4dead2/bin64/client.dll', 'left4dead2/bin64/server.dll', 'left4dead2/bin64/matchmaking.dll']) {
        const image = Buffer.alloc(512);
        image.write('MZ');
        image.writeUInt32LE(64, 60);
        image.write('PE', 64);
        image.writeUInt16LE(0x8664, 68);
        image.writeUInt16LE(240, 84);
        image.writeUInt16LE(file.endsWith('.dll') ? 0x2002 : 2, 86);
        image.writeUInt16LE(0x20b, 88);
        data.set(file.replace('bin64/', 'bin/'), image);
        manifest.files.push({path: file, bytes: image.length, sha256: digest(image)});
    }
    return {manifest, read: p => data.get(p), digest};
}

test('checks the isolated tree against the intended shipping destinations', () => {
    const {manifest, read} = fixture();
    assert.deepEqual(checkLayout(manifest, read), {files: 11, bytes: 5632});
    manifest.files.pop();
    assert.throws(() => checkLayout(manifest, read), /Missing runtime modules/);
});

test('rejects case collisions, misrouted modules and paths outside the binary directories', () => {
    const {manifest, read} = fixture();
    const row = manifest.files.at(-1);
    for (const path of ['bin64/matchmaking.dll', 'bin64/../config.cfg', 'left4dead2/bin64/../server.dll',
        'bin64/other:server.dll', 'bin64/other\\server.dll']) {
        row.path = path;
        assert.throws(() => checkLayout(manifest, read), /Unexpected runtime destination/);
    }
    row.path = 'bin64/ENGINE.dll';
    assert.throws(() => checkLayout(manifest, read), /Duplicate runtime module/);
});

test('rejects changed bytes and incorrect ABI even with a matching hash', () => {
    for (const [offset, value] of [[68, 0x14c], [88, 0x10b], [86, 2], [60, 0xffff]]) {
        const {manifest, read, digest} = fixture();
        const dll = read('bin/launcher.dll');
        dll.writeUInt16LE(value, offset);
        assert.throws(() => checkLayout(manifest, read), /Staged bytes differ/);
        manifest.files[1].sha256 = digest(dll);
        assert.throws(() => checkLayout(manifest, read), /Invalid x64 PE/);
    }
});

test('substitutes only the registered installation entry and checks all bundled names', () => {
    const {installManifest} = require('../../scripts/prepare-runtime.cjs');
    const {manifest, read, digest} = fixture();
    const stage = read('left4dead2.exe');
    assert.throws(() => installManifest(manifest, read, stage), /Wrong entry point/);
    const prefix = Buffer.concat([stage, Buffer.from('L4D2ResolveInstalledModule\0')]);
    const modules = manifest.files.slice(1).map(row => Buffer.from(row.path.split('/').pop() + '\0', 'utf16le'));
    const missing = Buffer.concat([prefix, ...modules.slice(1)]);
    assert.throws(() => installManifest(manifest, read, missing), /Unregistered DLL: launcher.dll/);
    const exe = Buffer.concat([prefix, ...modules]);
    const installed = installManifest(manifest, read, exe);
    assert.deepEqual(installed.files[0], {path: 'left4dead2.exe', bytes: exe.length, sha256: digest(exe)});
    assert.equal(manifest.files[0].sha256, digest(stage));
    assert.deepEqual(installed.files.slice(1), manifest.files.slice(1));
    exe.writeUInt16LE(0x14c, 68);
    assert.throws(() => installManifest(manifest, read, exe), /Invalid x64 PE/);
});
