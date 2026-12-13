'use strict';

// Offline integration sample. Only the reviewed single-layer floor is eligible.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const {execFileSync} = require('node:child_process');
const {build, overrides} = require('./import-pbr.cjs');
const {convertNormals} = require('./remix-batch.cjs');
const {material, indexVpk, mapInputs} = require('./world-pbr.cjs');
const revision = '723bfb0f129a76c2a916444cf6e56dc3e082d288';
const id = 'mat_717B3F9174312EB4';
const target = 'concrete/concrete_floor_10';
const layer = 'hq_world.usda';
const perf = path.resolve(__dirname, '../build/perf');
const game = path.resolve(perf, '../windows/x64/release/game');

function mapping(audit, map, entries) {
    assert.equal(audit.revision, revision);
    const hash = id.slice(4);
    assert.deepEqual(audit.targets[hash], [layer]);
    const matches = audit.matches.filter(row => row.hash === hash);
    assert.equal(matches.length, 1);
    const [match] = matches;
    const vmt = 'materials/' + target + '.vmt';
    assert.equal(match.vtf, 'materials/' + target + '.vtf');
    assert.equal(match.method, 'xxh3_64');
    assert.equal(match.mip, 0);
    assert.deepEqual(match.baseReferences, [vmt]);
    assert(map.direct.has(vmt), 'No direct BSP reference');
    const dependencies = [vmt, match.vtf].map(key => {
        assert(!map.embedded.has(key), 'Map override: ' + key);
        const entry = entries.get(key);
        assert(entry && path.basename(path.dirname(entry.source)) === 'left4dead2', 'Unexpected stock source');
        return {path:key, source:'left4dead2/pak01_dir.vpk', crc:entry.crc.toString(16).padStart(8, '0')};
    });
    assert.equal(material(entries.get(vmt).data.toString('utf8')).base, target);
    assert.equal(dependencies[1].crc, match.crc);
    return {revision, layer, materials:[{id, material:target, dependencies}]};
}

function prepare(run,python) {
    assert(/^[a-z0-9][a-z0-9-]{0,35}$/.test(run || '') && python, 'Usage: node scripts/remix-floor.cjs run-name python');
    assert.equal(fs.realpathSync(perf), perf);
    const audit = JSON.parse(fs.readFileSync(path.join(perf, 'remix-all-audit.json')));
    const map = mapInputs(path.join(game, 'left4dead2/maps/c1m2_streets.bsp'));
    const entries = new Map();
    const wanted = new Set(['vmt','vtf'].map(ext => 'materials/' + target + '.' + ext));
    for (const dir of ['update','left4dead2_dlc3','left4dead2_dlc2','left4dead2_dlc1','left4dead2'])
        indexVpk(path.join(game, dir, 'pak01_dir.vpk'), wanted, entries);
    const config = mapping(audit, map, entries);
    const root = path.join(perf, 'remix-floor-' + run);
    fs.mkdirSync(root);
    const input = path.join(root, 'source');
    fs.mkdirSync(input);
    function copy(relative) {
        assert(/^[a-z0-9_.-]+(?:\/[a-z0-9_.-]+)*$/i.test(relative) && !relative.includes('..'));
        const data = execFileSync('git', ['-C', path.join(perf,'references/l4d2-rtx-base-mod'),
            'show', revision + ':mods/l4d2rtx/' + relative], {maxBuffer: 32*1024*1024});
        const file = path.join(input, relative);
        fs.mkdirSync(path.dirname(file), {recursive:true});
        fs.writeFileSync(file, data);
        return data;
    }
    const entry = overrides(copy(layer).toString('utf8')).get(id);
    assert.deepEqual(entry.issues, []);
    assert.deepEqual(Object.keys(entry.fields).sort(),['albedo','fallback','normal','roughness']);
    assert.equal(entry.fields.fallback,1);
    for (const channel of ['albedo','normal','roughness']) copy(entry.fields[channel].replace(/^\.\//, ''));
    const normal = entry.fields.normal.replace(/^\.\//,'');
    const decoded = convertNormals(input,run,python,[{hash:id.slice(4),fields:{normal}}],true).get(normal);
    const [{material,dependencies}] = config.materials;
    const {albedo,roughness} = entry.fields;
    config.materials = [{material,dependencies,fields:{albedo,normal:decoded.file,roughness}}];
    delete config.layer;
    fs.writeFileSync(path.join(input,'mapping.json'), JSON.stringify(config,null,2));
    const valid = path.join(root, 'valid'), retry = path.join(root, 'retry');
    fs.mkdirSync(valid);
    const local = path.join(valid, 'local');
    const report = build(input, config, local);
    assert.equal(report.imported.length, 1);
    assert.equal(report.imported[0].maps.normal.sha256,decoded.sha256);
    const {values} = report.imported[0];
    assert.equal(values.source_digest, 'crc32:27e2df72');
    fs.mkdirSync(retry);
    for (const folder of ['local','base']) fs.cpSync(local, path.join(retry,folder), {recursive:true});
    // Exercise late channel failure after two textures have already loaded.
    fs.truncateSync(path.join(retry, 'local', values.roughness), 148);
    console.log(root);
}
if (require.main === module) prepare(process.argv[2],process.argv[3]);
module.exports = {mapping};
