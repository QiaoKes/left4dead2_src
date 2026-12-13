'use strict';

// Generate read-only test inputs under build/perf. Both versions of the Patch
// have the same logical VMT, addon filename and base VTF. Only the include differs.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const { crc32 } = require('node:zlib');
const { execFileSync } = require('node:child_process');
const { stockFloor } = require('../../scripts/ai-floor-source.cjs');
const { build } = require('../../scripts/import-pbr.cjs');
const { fixtureTexture } = require('../../scripts/world-pbr.cjs');
const [sample, name] = process.argv.slice(2);
for (const value of [sample, name]) assert(/^[a-z0-9][a-z0-9-]{0,40}$/.test(value || ''));
const perf = path.resolve(__dirname, '../../build/perf');
assert.equal(fs.realpathSync(perf), perf);
const root = path.join(perf, 'overrides-' + name);
fs.mkdirSync(root);
const original = stockFloor();
const material = 'concrete/concrete_floor_02';
const key = 'materials/' + material + '.vmt';
const include = 'materials/concrete/test_parent.vmt';
const patch = Buffer.from('Patch\n{\n "include" "' + include + '"\n}\n');
const disabled = Buffer.from(original.vmt.toString().trimEnd().slice(0,-1) + ' "$pbrversion" "0"\n}\n');
const hex = n => n.toString(16).padStart(8, '0');
const extraKey = 'materials/concrete/test_albedo.vtf';
const extraParent = Buffer.from(original.vmt.toString().trimEnd().slice(0,-1) + ' "$albedo" "concrete/test_albedo"\n}\n');
for (const variant of ['patch','changed','disabled','extra','replaced']) {
    const dir = path.join(root, variant);
    const extra = variant === 'extra' || variant === 'replaced';
    const files = extra ? [[key,patch],[include,extraParent],[extraKey,fixtureTexture(variant === 'extra' ? [135,135,135] : [161,122,116])]] :
        variant === 'disabled' ? [[key, disabled]] :
        [[key, patch], [include, variant === 'patch' ? original.vmt : Buffer.concat([original.vmt, Buffer.from('// edited\n')])]];
    const stage = path.join(dir, 'source');
    fs.mkdirSync(path.join(stage, 'materials/concrete'), {recursive:true});
    for (const [file, data] of files) fs.writeFileSync(path.join(stage, file), data);
    const fixture = 'override-' + name + '-' + variant;
    assert(!fs.existsSync(path.join(perf, 'fixtures', fixture)));
    execFileSync('pwsh', ['-NoProfile','-File',path.join(__dirname,'new-fixture-vpk.ps1'),
        '-Name',fixture,'-Source',stage], {windowsHide:true});
    fs.mkdirSync(path.join(dir, 'addons'));
    fs.copyFileSync(path.join(perf, 'fixtures', fixture, 'pak01_dir.vpk'), path.join(dir, 'addons/test.vpk'));
    fs.writeFileSync(path.join(dir, 'addonlist.txt'), '"AddonList" { "test.vpk" "1" }\n');
    if (variant === 'changed' || variant === 'replaced') continue;
    const dependencies = files.filter(([file]) => file.endsWith('.vmt')).map(([file,data]) => ({path:file,source:'addons/test.vpk',crc:hex(crc32(data))}));
    dependencies.push({path:original.dependencies[1].name,source:'left4dead2/pak01_dir.vpk',crc:hex(original.dependencies[1].crc32)});
    if (extra) dependencies.push({path:extraKey,source:'addons/test.vpk',crc:hex(crc32(files[2][1]))});
    const fields = {albedo:'albedo.dds', normal:'normal.dds', roughness:'roughness.dds',
        detail:'detail.dds', detail_factor:0.72, probe:'maps/c1m2_streets/c2432_5120_489'};
    const report = build(path.join(perf, 'courtyard-dds', sample),
        {revision:sample+'-'+variant, materials:[{material,dependencies,fields}]}, path.join(dir, 'local'));
    assert.deepEqual(report.skipped, []);
    console.log(variant, report.imported[0].values.source_digest);
}
