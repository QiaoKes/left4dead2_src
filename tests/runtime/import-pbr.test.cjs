'use strict';

const { test } = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const { tmpdir } = require('node:os');
const { build, layout, overrides, sourceDigest } = require('../../scripts/import-pbr.cjs');

function dds(format) {
    const data = Buffer.alloc(148 + (format === 80 ? 8 : 16) * 3, 0);
    for (const [offset, value] of Object.entries({ 0: 0x20534444, 4: 124, 8: 0xa1007,
        12: 4, 16: 4, 20: format === 80 ? 8 : 16, 28: 3, 76: 32, 80: 4, 84: 0x30315844,
        108: 0x401008, 128: format, 132: 3, 140: 1 })) data.writeUInt32LE(value, Number(offset));
    return data.fill(0x77, 148);
}
const material = 'import_test/rough_brushed';
const dependencies = ['vmt', 'vtf'].map((suffix, i) => ({
    path: 'materials/' + material + '.' + suffix, source: 'offline-test', crc: i ? '12345678' : 'abcdef01'
}));
const shader = `#usda 1.0
over "RootNode"
{
    over "Looks"
    {
        over "mat_AB"
        {
            over "Shader"
            {
                asset inputs:diffuse_texture = @./a.dds@
                asset inputs:normalmap_texture = @./n.dds@ (
                    colorSpace = "auto"
                )
                float inputs:reflection_roughness_constant = 1
                asset inputs:reflectionroughness_texture = @./r.dds@
                float inputs:metallic_constant = 0
            }
        }
    }
}`;
function fixture(t, row, text = shader) {
    const root = fs.mkdtempSync(path.join(tmpdir(), 'pbr-import-'));
    t.after(() => fs.rmSync(root, { recursive: true, force: true }));
    fs.writeFileSync(path.join(root, 'world.usda'), text);
    for (const [name, format] of Object.entries({ a: 98, n: 83, r: 80 })) fs.writeFileSync(path.join(root, name + '.dds'), dds(format));
    const out = path.join(root, 'result');
    const config = { revision: 'fixture', layer: 'world.usda', materials: [{ material, dependencies, ...row }] };
    return { ...build(root, config, out), out, config, root };
}
test('USD preserves BC blocks, resolves roughness texture before scalar, and records both', t => {
    const { imported, out, root, config } = fixture(t, { id: 'mat_AB' });
    const { values, authored } = imported[0];
    assert.equal(authored.fallback, 1);
    assert.equal(values.source_digest, 'crc32:8203c760');
    for (const [channel, format] of Object.entries({ albedo: 98, normal: 83, roughness: 80 }))
        assert.deepEqual(fs.readFileSync(path.join(out, values[channel])), dds(format));
    assert.match(fs.readFileSync(path.join(out, 'materials.kv'), 'utf8'), /"metallic" "0"/);
    assert.throws(() => build(root, config, out), /EEXIST/);
});
test('manual mapping, scalar zero and unmapped USD audit', t => {
    const result = fixture(t, { fields: { albedo: 'a.dds', roughness: 0 } });
    assert.equal(result.imported[0].values.roughness, 0);
    assert.equal(result.skipped[0].reason, 'unmapped');
});
test('original albedo is explicit and exclusive, with a real enhancement and no copied base', t => {
    for (const extra of [{roughness:0},{normal:'n.dds',roughness:'r.dds'}]) {
        const {imported,out} = fixture(t,{fields:{original_albedo:1,...extra}});
        assert.equal(imported[0].values.original_albedo,1);
        assert.equal(imported[0].values.source_digest,'crc32:8203c760');
        const kv = fs.readFileSync(path.join(out,'materials.kv'),'utf8');
        assert.match(kv,/"original_albedo" "1"/);
        assert.doesNotMatch(kv,/"albedo"/);
        assert.equal(fs.readdirSync(out).filter(f=>f.endsWith('.dds')).length,extra.normal ? 2 : 0);
    }
    for (const fields of [{roughness:0},{original_albedo:1},{original_albedo:1,probe:'maps/test'},
        {original_albedo:1,albedo:'a.dds',roughness:0},{original_albedo:1,albedo:'',roughness:0},
        ...[0,2,true,'1'].map(original_albedo=>({original_albedo,normal:'n.dds'}))])
        assert.equal(fixture(t,{fields}).imported.length,0);
    const noBase = shader.replace('asset inputs:diffuse_texture = @./a.dds@','');
    assert.equal(fixture(t,{id:'mat_AB'},noBase).imported.length,0);
});
test('unsupported USD semantics or color metadata reject the entire candidate', t => {
    const remix = fixture(t,{id:'mat_AB'},shader.replace('n.dds','asset_normal_dx_OTH_Normal.n.rtex.dds'));
    assert.match(remix.skipped[0].reason,/offline conversion/);
    for (const line of ['asset inputs:height_texture = @./h.dds@', 'float inputs:metallic_constant = 1',
        'float inputs:metallic_constant.connect = </other>','float inputs:reflection_roughness_constant = -1']) {
        const result = fixture(t, { id: 'mat_AB' }, shader.replace('asset inputs:diffuse', line + '\nasset inputs:diffuse'));
        assert.equal(result.imported.length, 0);
        assert.match(result.skipped[0].reason, /unsupported|duplicate|invalid/);
    }
    assert.equal(fixture(t, { id: 'mat_AB' }, shader.replace('"auto"', '"sRGB"')).imported.length, 0);
    assert.throws(() => overrides(shader.replace('over "Looks"', 'def "Looks"')), /Expected/);
});
test('missing, conflicting, escaping and invalid manual inputs produce no payloads', t => {
    for (const fields of [{ albedo: '../a.dds' }, { albedo: 'a.dds', normal: 'missing.dds' },
        { albedo: 'a.dds', roughness: 0, orm: 'a.dds' }, { albedo: 'a.dds', metallic: 2 }, { albedo: 'n.dds' }]) {
        const result = fixture(t, { fields });
        assert.deepEqual(fs.readdirSync(result.out).sort(), ['materials.kv', 'report.json']);
        assert.equal(result.imported.length, 0);
    }
});
test('source digest tracks origin and record order', () => {
    const digest = records => sourceDigest(material, records);
    const patch = { ...dependencies[0], path: 'materials/path/patch.vmt' };
    assert.notEqual(digest(dependencies), digest([{ ...dependencies[0], source: 'mod' }, dependencies[1]]));
    assert.notEqual(digest([dependencies[0], patch, ...dependencies]), digest([dependencies[0], ...dependencies, patch]));
    assert.throws(() => digest(dependencies.slice(1)));
});
test('truncation, arrays, extra levels and trailing bytes are rejected', () => {
    for (const data of [dds(99).subarray(0, 195), Buffer.concat([dds(99), Buffer.alloc(1)])])
        assert.throws(() => layout(data, 'albedo'));
    for (const [offset, value] of [[28, 4], [140, 2], [136, 4], [20, 77], [16, 0]]) {
        const data = dds(99);
        data.writeUInt32LE(value, offset);
        assert.throws(() => layout(data, 'albedo'));
    }
});
test('courtyard detail/probe fields and full original digest are reproducible', t => {
    const name = 'concrete/concrete_floor_02';
    const records = [2540067454, 1189634387].map((crc, i) => ({
        path: 'materials/' + name + (i ? '.vtf' : '.vmt'), source: 'left4dead2/pak01_dir.vpk',
        crc: crc.toString(16).padStart(8, '0')
    }));
    assert.equal(sourceDigest(name, records), 'crc32:ba497290');
    const fields = { albedo: 'a.dds', detail: 'a.dds', detail_factor: 0.72, detail_scale: 1,
        probe: 'maps/c1m2_streets/c2432_5120_489' };
    const result = fixture(t, { fields });
    assert.equal(result.imported[0].values.detail_factor, 0.72);
    assert.equal(result.imported[0].values.probe, fields.probe);
    for (const invalid of [{ probe: 'env_cubemap' }, { detail_scale: 16385 }, { probe: '../source' }])
        assert.equal(fixture(t, { fields: { ...fields, ...invalid } }).imported.length, 0);
});
test('audit inspects unmapped DDS without copying or binding them', t => {
    const { config, root } = fixture(t, { id: 'mat_AB' });
    const out = path.join(root, 'audit');
    const report = build(root, { ...config, audit: true, materials: [] }, out);
    assert.deepEqual(report.imported, []);
    assert.equal(report.skipped[0].maps.normal.format, 83);
    assert.deepEqual(fs.readdirSync(out).sort(), ['materials.kv', 'report.json']);
});
