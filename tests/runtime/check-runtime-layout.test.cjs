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
        'bin64/valve_avi.dll', 'bin64/avformat-62.dll', 'bin64/avcodec-62.dll', 'bin64/avutil-60.dll',
        'bin64/swscale-9.dll', 'bin64/swresample-6.dll',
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
    const notice = Buffer.from('GNU LESSER GENERAL PUBLIC LICENSE');
    data.set('bin/FFmpeg-LGPL.txt', notice);
    manifest.files.push({path:'bin64/FFmpeg-LGPL.txt', bytes:notice.length, sha256:digest(notice)});
    const pack = Buffer.alloc(104);
    pack.write('L4D2SM5\0');
    [1, 2, 1, 1, 1, 2].forEach((v,i) => pack.writeUInt32LE(v,8+i*4));
    createHash('sha256').update(pack.subarray(0,32)).update(pack.subarray(64)).digest().copy(pack,32);
    data.set('bin/shaders/dx11_sm5.bin', pack);
    manifest.files.push({path:'bin64/shaders/dx11_sm5.bin', bytes:pack.length, sha256:digest(pack)});
    return {manifest, read: p => data.get(p), digest};
}

test('rejects deep diagnostic runtimes before packaging', () => {
    const {installManifest} = require('../../scripts/prepare-runtime.cjs');
    const {manifest, read} = fixture();
    manifest.files.push({path:'bin64/client_tracy.dll'});
    assert.throws(() => installManifest(manifest, read), /Tracy diagnostic/);
    manifest.files.pop();
    read('bin/engine.dll').write('-perfstacks\0', 256);
    assert.throws(() => installManifest(manifest, read), /Stack sampler/);
});

test('checks the isolated tree against the intended shipping destinations', () => {
    const {manifest, read} = fixture();
    assert.deepEqual(checkLayout(manifest, read), {files: 19, bytes: 8841});
    manifest.files.pop();
    assert.throws(() => checkLayout(manifest, read), /Missing runtime modules/);
});

test('requires the video backend and redistribution notice', () => {
    for (const name of ['FFmpeg-LGPL.txt', 'valve_avi.dll', 'avcodec-62.dll']) {
        const {manifest, read} = fixture();
        manifest.files = manifest.files.filter(row => row.path !== 'bin64/' + name);
        assert.throws(() => checkLayout(manifest, read), /Missing runtime modules/);
    }
});

test('rejects corrupt SM5 even with a new manifest digest', () => {
    const {manifest, read, digest} = fixture();
    const pack = read('bin/shaders/dx11_sm5.bin');
    pack[102] ^= 1;
    manifest.files.at(-1).sha256 = digest(pack);
    assert.throws(() => checkLayout(manifest, read), /Invalid SM5/);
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
    assert.deepEqual(installed.files[0], {path: 'left4dead2_x64.exe', bytes: exe.length, sha256: digest(exe)});
    assert.equal(manifest.files[0].sha256, digest(stage));
    assert.deepEqual(installed.files.slice(1), manifest.files.slice(1));
    exe.writeUInt16LE(0x14c, 68);
    assert.throws(() => installManifest(manifest, read, exe), /Invalid x64 PE/);
});

test('legacy coexistence requires x86 PE32 DLLs, separate from AMD64 installed files', () => {
    const {legacyDLL} = require('../../scripts/prepare-runtime.cjs');
    const {read} = fixture();
    const dll = read('bin/launcher.dll');
    const check = () => legacyDLL(dll,'launcher.dll');
    assert.throws(check, /legacy x86 DLL/);
    dll.writeUInt16LE(0x14c,68);
    assert.throws(check, /legacy x86 DLL/);
    dll.writeUInt16LE(0x10b,88);
    assert.equal(check(),dll);
    dll.writeUInt16LE(2,86);
    assert.throws(check, /legacy x86 DLL/);
    assert.throws(() => legacyDLL(Buffer.alloc(20),'engine.dll'), /legacy x86 DLL/);
});

test('PowerShell installation gate accepts only program destinations and one fixture root',
    {skip: process.platform !== 'win32'}, () => {
        const {execFileSync} = require('node:child_process');
        const fs = require('node:fs');
        const path = require('node:path');
        const dir = fs.mkdtempSync(path.join(require('node:os').tmpdir(), 'l4d2-layout-'));
        try {
            fs.mkdirSync(path.join(dir, '游戏 Game Root'));
            execFileSync('powershell.exe', ['-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass', '-Command', `
                $ErrorActionPreference = 'Stop'
                . ./scripts/runtime-files.ps1
                $fixture = Get-RuntimeFixtureRoot $env:TEST_INSTALL_ROOT
                if (!(Test-Path -LiteralPath $fixture)) { throw 'Missing Unicode fixture' }
                [void][IO.Directory]::CreateDirectory("$env:TEST_INSTALL_ROOT/Game Root")
                try { Get-RuntimeFixtureRoot $env:TEST_INSTALL_ROOT; throw 'Accepted ambiguous root' }
                catch { if ($_.Exception.Message -notlike 'Expected exactly one*') { throw } }
                foreach ($file in 'left4dead2_x64.exe','bin64/D3DX9_43.dll','left4dead2/bin64/client.dll') {
                    Assert-RuntimeDestination $file
                }
                foreach ($file in 'left4dead2.exe','bin64/../../other.dll','cfg/config.cfg','bin64/a:b.dll',
                    'left4dead2/bin64/../server.dll',('bin64/a.dll' + [char]10)) {
                    try { Assert-RuntimeDestination $file; throw 'Accepted invalid destination' }
                    catch { if ($_.Exception.Message -notlike 'Unexpected runtime destination*') { throw } }
                }
                exit 0
            `], {cwd:path.resolve(__dirname,'../..'), env:{...process.env, TEST_INSTALL_ROOT:dir}, windowsHide:true});
        } finally {
            fs.rmdirSync(path.join(dir, '游戏 Game Root'));
            if (fs.existsSync(path.join(dir, 'Game Root'))) fs.rmdirSync(path.join(dir, 'Game Root'));
            fs.rmdirSync(dir);
        }
    });

test('rejects capture-enabled modules even when staged hashes are valid', () => {
    const {installManifest} = require('../../scripts/prepare-runtime.cjs');
    const {manifest, read, digest} = fixture();
    const shader = read('bin/shaderapidx11.dll');
    shader.write('-rendercapture\0', 256);
    manifest.files.find(row => row.path.endsWith('shaderapidx11.dll')).sha256 = digest(shader);
    assert.throws(() => installManifest(manifest, read, read('left4dead2.exe')), /Diagnostic ShaderAPI/);
});
