'use strict';
// Build a disposable game fixture outside the archive. The entry and DLLs are
// installed by package-runtime.ps1 only after a complete ZIP round trip.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const {checkLayout, checkPE, profileDirectory, checkReceipt} = require('./check-runtime-layout.cjs');
const {createHash} = require('node:crypto');
const sha = data => createHash('sha256').update(data).digest('hex');
const root = path.resolve(__dirname,'..');
const stage = profileDirectory('release');
const game = path.join(stage,'game');

function installManifest(manifest, read, exe) {
    assert(!manifest.files?.some(row => /(?:^|\/)client_tracy\.dll$/i.test(row.path)),
        'Tracy diagnostic runtime in package');
    checkLayout(manifest, file => {
        const image = read(file);
        if (/^bin\/engine\.dll$/i.test(file))
            assert(!image.includes(Buffer.from('-perfstacks\0')), 'Stack sampler in package');
        if (/^bin\/shaderapidx(?:9|11)\.dll$/i.test(file))
            assert(!image.includes(Buffer.from('-rendercapture\0')), 'Diagnostic ShaderAPI in package: '+file);
        return image;
    });
    checkPE(exe, 'left4dead2_x64.exe');
    assert(exe.includes(Buffer.from('L4D2ResolveInstalledModule\0')), 'Wrong entry point');
    for (const {path:file} of manifest.files) {
        if (!file.endsWith('.dll')) continue;
        const dll = path.posix.basename(file);
        assert(exe.includes(Buffer.from(dll+'\0','utf16le')), 'Unregistered DLL: '+dll);
    }
    const files = manifest.files.map(row => row.path === 'left4dead2.exe'
        ? {path:'left4dead2_x64.exe', bytes:exe.length, sha256:sha(exe)} : row);
    return {version:1, files};
}

function populate(src, dest, seed=false) {
    fs.mkdirSync(dest, {recursive:true});
    assert.equal(fs.realpathSync(dest),dest);
    for (const item of fs.readdirSync(src,{withFileTypes:true})) {
        const from = path.join(src,item.name), to = path.join(dest,item.name);
        // Leave the enhancement audio to the manifest. Never hard-link it
        // into a different profile or a fixture that unpacks over the files.
        if (item.name.toLowerCase()==='reborn' && path.basename(src).toLowerCase()==='sound') continue;
        if (/^(bin(?:64)?|addons|screenshots|save|downloads|testscripts|reslists|ems|logs)$/i.test(item.name)) continue;
        if (item.isSymbolicLink()) throw Error('Linked stage directory: '+from);
        if (/^(config(_x64)?\.cfg|autoexec.*|video(defaults)?(_x64)?\.txt)$/i.test(item.name)) continue;
        if (seed && /^(addonlist\.txt|.*\.(bat|ps1|cmd|lnk))$/i.test(item.name)) continue;
        if (item.isDirectory()) populate(from,to,seed);
        else if (item.isFile() && !/\.(dll|exe|mdmp|log|tmp|bak|asi|pdb)$/i.test(item.name)) {
            if (seed && fs.existsSync(to)) continue;
            // Only immutable game resources share storage. All mutable files
            // including settings, caches and scripts are independent copies.
            if (/\.(vpk|wav|vcd)$/i.test(item.name)) fs.linkSync(from,to);
            else fs.copyFileSync(from,to,fs.constants.COPYFILE_EXCL);
        }
    }
}

// Read-only x86 fixtures stay outside the archive and are never hard-linked.
function legacyDLL(image, name) {
    const pe = image.length >= 64 ? image.readUInt32LE(60) : 0;
    if (pe < 64 || pe + 26 > image.length || image.readUInt16LE(0) !== 0x5a4d ||
        image.readUInt32LE(pe) !== 0x4550 || image.readUInt16LE(pe + 4) !== 0x14c ||
        image.readUInt16LE(pe + 24) !== 0x10b || !(image.readUInt16LE(pe + 22) & 0x2000))
        throw Error('Expected a legacy x86 DLL: '+name);
    return image;
}

function prepare(run, withGame, legacyRoot, chineseRoot) {
    assert(/^[a-z0-9][a-z0-9-]{0,39}$/.test(run || ''), 'Invalid isolation run name');
    const out = path.join(root,'build/perf','install-'+run);
    for (const dir of [stage,game]) assert.equal(fs.realpathSync(dir),dir);
    fs.mkdirSync(path.dirname(out), {recursive:true});
    assert.equal(fs.realpathSync(path.dirname(out)), path.dirname(out));
    const manifest = JSON.parse(fs.readFileSync(path.join(stage,'runtime-layout.json')));
    checkReceipt(manifest, JSON.parse(fs.readFileSync(path.join(stage,'build-info.json'))), 'release');
    assert(manifest.mode === 'release' && manifest.flags?.release_ltcg === true,
        'Build the optimized Release profile first');
    for (const name of ['client_trace','simulation_trace','perf_background','perf_symbols',
                        'dev_incremental','render_capture','bone_probe','tests','sdk_checks'])
        assert.equal(manifest.flags[name],false,'Unexpected release option: '+name);
    const installed = installManifest(manifest, name => fs.readFileSync(path.join(game,name)),
        fs.readFileSync(path.join(stage,'launcher_install.exe')));
    fs.mkdirSync(out);
    fs.writeFileSync(path.join(out,'install.json'), JSON.stringify(installed,null,2));
    if (withGame) {
        const dest = path.join(out,chineseRoot ? '游戏 Game Root' : 'Game Root');
        fs.mkdirSync(dest);
        for (const dir of ['left4dead2','left4dead2_dlc1','left4dead2_dlc2','left4dead2_dlc3','update','hl2','platform']) {
            const src=path.join(game,dir);
            assert.equal(fs.realpathSync(src),src);
            populate(src,path.join(dest,dir));
        }
        fs.copyFileSync(path.join(game,'steam_appid.txt'),path.join(dest,'steam_appid.txt'));
        fs.mkdirSync(path.join(dest,'left4dead2/testscripts'));
        const sentinels={};
        // Stock files are sentinels, never part of the ZIP.
        const original = 'left4dead2.exe';
        const image = legacyRoot ? fs.readFileSync(path.join(legacyRoot,original)) : Buffer.from('Stock entry');
        fs.writeFileSync(path.join(dest,original),image,{flag:'wx'});
        sentinels[original]=sha(image);
        for (const name of ['config.cfg','autoexec.cfg']) {
            const rel='left4dead2/cfg/'+name, data=Buffer.from('echo X86_CONFIG_EXECUTED\n');
            fs.writeFileSync(path.join(dest,rel),data,{flag:'wx'});
            sentinels[rel]=sha(data);
        }
        for (const name of ['video.txt','videodefaults.txt','video.bak']) {
            const rel='left4dead2/cfg/'+name, file=path.join(dest,rel);
            if (!fs.existsSync(file)) {
                const fixture = name === 'video.txt'
                    ? '"VideoConfig"\\n{\\n\\t"setting.mat_queue_mode"\\t\\t"-1"\\n}\\n'
                    : 'Stock video fixture';
                fs.writeFileSync(file,fixture,{flag:'wx'});
            }
            if (name === 'video.txt') {
                let text = fs.readFileSync(file,'utf8');
                if (/"setting\.mat_queue_mode"\s+"\s*-?\d+\s*"/.test(text)) {
                    text = text.replace(/("setting\.mat_queue_mode"\s+"\s*)-?\d+(\s*")/,
                        '$1-1$2');
                } else {
                    text = text.replace(/\s*}\s*$/, '\n\t"setting.mat_queue_mode"\t\t"-1"\n}\n');
                }
                fs.writeFileSync(file,text);
            }
            sentinels[rel]=sha(fs.readFileSync(file));
        }
        for (const name of ['bin/launcher.dll','bin/engine.dll','left4dead2/bin/client.dll','left4dead2/bin/server.dll',
            'dxgi.dll','left4dead2/save/fixture.txt','left4dead2/cfg/fixture.cfg',
            'left4dead2/ems/fixture.txt','enhanced/packs/local/keep.txt']) {
            const f=path.join(dest,name);
            fs.mkdirSync(path.dirname(f),{recursive:true});
            const legacy = legacyRoot && name.endsWith('.dll') && path.join(legacyRoot,name);
            // The root proxy is optional on an unmodified game installation.
            const data=legacy && (name !== 'dxgi.dll' || fs.existsSync(legacy))
                ? legacyDLL(fs.readFileSync(legacy),name)
                : Buffer.from('Inert installation fixture: '+name);
            fs.writeFileSync(f,data,{flag:'wx'});
            sentinels[name]=sha(data);
        }
        fs.writeFileSync(path.join(out,'sentinels.json'),JSON.stringify(sentinels,null,2));
    }
    return out;
}
if (require.main === module) {
    const chineseRoot = process.argv[3] === '--game-zh';
    console.log(prepare(process.argv[2],chineseRoot || process.argv[3]==='--game',process.argv[4],chineseRoot));
}
module.exports={installManifest, legacyDLL, populate};
