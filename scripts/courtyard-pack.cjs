'use strict';

// Package only the stock courtyard pilot. The VPK index is the runtime
// identity. The numbered chunk below is the encoder's physical input.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const { createHash } = require('node:crypto');
const { build, layout } = require('./import-pbr.cjs');

// Only discard the 2K BC7 blocks. Re-encoding the 1K tail would introduce
// a second variable into the mip comparison.
function albedoTail(data) {
    const { width, height, levels, format } = layout(data, 'albedo');
    assert.deepEqual([width, height, levels, format], [2048, 2048, 12, 99]);
    const out = Buffer.concat([data.subarray(0, 148), data.subarray(148 + width * height)]);
    for (const [offset, value] of [[12, 1024], [16, 1024], [20, 1024 * 1024], [28, 11]])
        out.writeUInt32LE(value, offset);
    layout(out, 'albedo');
    return out;
}

// Use the area mean of the finest BC4 level as the constant control.
function meanRoughness(data) {
    const {width,height,format} = layout(data, 'roughness');
    assert.equal(format, 80);
    assert(width % 4 === 0 && height % 4 === 0);
    let sum = 0;
    const offset = data.toString('ascii',84,88) === 'DX10' ? 148 : 128;
    for (let p=offset; p<offset+width*height/2; p+=8) {
        const a=data[p], b=data[p+1], n=a>b ? 7 : 5;
        const palette=[a,b];
        for (let k=1;k<n;k++) palette.push(((n-k)*a+k*b)/n);
        if (n===5) palette.push(0,255);
        for (let j=2;j<8;j+=3) {
            let bits=data.readUIntLE(p+j,3);
            for (let k=0;k<8;k++,bits>>>=3) sum+=palette[bits&7];
        }
    }
    return Number((sum/(255*width*height)).toFixed(6));
}
function verifySoftTop(original, filtered, changed = 1) {
    assert([1, 2].includes(changed));
    assert.equal(original.length, filtered.length, 'Invalid chain size');
    assert(original.subarray(0, 148).equals(filtered.subarray(0, 148)), 'Changed header');
    layout(original, 'albedo');
    assert.equal(original.readUInt32LE(16), 2048);
    assert.equal(original.readUInt32LE(128), 99);
    let begin = 148;
    for (let i=0; i<changed; i++) {
        const end = begin + (2048 >> i) ** 2;
        assert(!original.subarray(begin, end).equals(filtered.subarray(begin, end)), 'Identical top');
        begin = end;
    }
    assert(original.subarray(begin).equals(filtered.subarray(begin)), 'Changed lower mips');
}

module.exports = { albedoTail, meanRoughness, verifySoftTop };
if (require.main !== module) return;

const [, , sample, run, mode] = process.argv;
assert(mode === undefined || mode === '--soft', 'Unknown courtyard variant');
for (const name of [sample, run])
    assert(/^[a-z0-9][a-z0-9-]{0,48}$/.test(name || ''), 'Usage: node scripts/courtyard-pack.cjs sample-v1 run-name');
const perf = path.resolve(__dirname, '../build/perf');
const root = path.join(perf, 'courtyard-dds', sample);
const base = path.join(perf, 'courtyard-packs');
assert.equal(fs.realpathSync(root), root);
const encode = JSON.parse(fs.readFileSync(path.join(root, 'encode.json'), 'utf8'));
const material = 'concrete/concrete_floor_02';
const dependencies = ['vmt', 'vtf'].map((ext, index) => {
    const record = encode.dependencies[index];
    assert.equal(record.name, 'materials/' + material + '.' + ext);
    assert(/\/left4dead2\/pak01_000\.vpk$/i.test(record.source.replaceAll('\\', '/')));
    return { path: record.name, source: 'left4dead2/pak01_dir.vpk', crc: record.crc32.toString(16).padStart(8, '0') };
});
for (const channel of ['albedo', 'normal', 'detail', 'orm', 'roughness']) {
    const data = fs.readFileSync(path.join(root, channel + '.dds'));
    assert.equal(createHash('sha256').update(data).digest('hex'), encode.maps[channel].sha256);
}
if (!fs.existsSync(base)) fs.mkdirSync(base);
assert.equal(fs.realpathSync(base), base);
const folder = path.join(base, run);
fs.mkdirSync(folder);
if (mode === '--soft') {
    const filtered = path.join(perf, 'courtyard-soft', run);
    assert.equal(fs.realpathSync(filtered), filtered);
    const info = JSON.parse(fs.readFileSync(path.join(filtered, 'filter.json'), 'utf8'));
    assert.equal(info.sample, sample);
    assert.equal(info.source, encode.maps.albedo.sha256);
    const albedo = fs.readFileSync(path.join(filtered,'albedo.dds'));
    assert.equal(createHash('sha256').update(albedo).digest('hex'), info.sha256);
    verifySoftTop(fs.readFileSync(path.join(root,'albedo.dds')), albedo, info.levelsChanged);
    const input = path.join(folder, 'input-soft');
    fs.mkdirSync(input);
    fs.writeFileSync(path.join(input, 'albedo.dds'), albedo);
    for (const name of ['normal.dds','detail.dds','roughness.dds'])
        fs.copyFileSync(path.join(root, name), path.join(input, name));
    const out = path.join(folder, 'soft');
    fs.mkdirSync(out);
    const fields = { albedo: 'albedo.dds', normal: 'normal.dds', detail: 'detail.dds',
        detail_factor: 0.36, detail_scale: 1, probe: 'maps/c1m2_streets/c2432_5120_489',
        roughness: 'roughness.dds', metallic: 0 };
    const report = build(input, { revision: sample + '/soft/' + info.sha256,
        materials: [{material, dependencies, fields}] }, path.join(out, 'local'));
    assert.deepEqual(report.skipped, []);
    console.log(report.imported[0].values.source_digest, out);
    return;
}
const tailRoot = path.join(folder, 'input-1k');
fs.mkdirSync(tailRoot);
for (const channel of ['albedo', 'normal', 'roughness', 'detail']) {
    const data = fs.readFileSync(path.join(root, channel + '.dds'));
    fs.writeFileSync(path.join(tailRoot, channel + '.dds'), channel === 'albedo' ? albedoTail(data) : data);
}
for (const variant of ['orm', 'bc4', 'bc4-half', '1k-half', '2k-plain', '1k-plain', 'flat-half', 'constant-half']) {
    const fields = { albedo: 'albedo.dds', normal: 'normal.dds', detail: 'detail.dds',
        detail_factor: variant.endsWith('-half') ? 0.36 : 0.72,
        detail_scale: 1, probe: 'maps/c1m2_streets/c2432_5120_489' };
    if (variant === 'orm') fields.orm = 'orm.dds';
    else Object.assign(fields, { roughness: 'roughness.dds', metallic: 0 });
    if (variant === 'flat-half') delete fields.normal;
    if (variant === 'constant-half') fields.roughness = meanRoughness(fs.readFileSync(path.join(root,'roughness.dds')));
    if (variant.endsWith('-plain')) {
        for (const name of ['detail', 'detail_factor', 'detail_scale']) delete fields[name];
    }
    const out = path.join(folder, variant);
    fs.mkdirSync(out);
    const report = build(variant.startsWith('1k-') ? tailRoot : root, { revision: sample + '/' + encode.source + '/' + encode.model.sha256,
        materials: [{ material, dependencies, fields }] }, path.join(out, 'local'));
    assert.deepEqual(report.skipped, []);
    console.log(report.imported[0].values.source_digest, out);
}
