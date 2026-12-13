'use strict';

// Read-only audit of the six isolated courtyard fixtures, independent of packaging.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const { createHash } = require('node:crypto');
const { buildVtf, validateVtf } = require('./concrete-vtf.cjs');
const { indexVpk, material, mapInputs } = require('./world-pbr.cjs');

const perf = path.resolve(__dirname, '../build/perf');
const game = path.resolve(__dirname, '../build/windows/x64/release/game');
const map = 'c1m2_streets', base = 'concrete/concrete_floor_02', probe = 'maps/' + map + '/c2432_5120_489';
const key = 'materials/' + base + '.vmt', texture = 'materials/' + base + '.vtf';
const sources = ['update', 'left4dead2_dlc3', 'left4dead2_dlc2', 'left4dead2_dlc1', 'left4dead2']
    .map(folder => path.join(game, folder, 'pak01_dir.vpk'));
const hash = bytes => createHash('sha256').update(bytes).digest('hex');
const json = file => JSON.parse(fs.readFileSync(file, 'utf8'));

function checkTier(bytes, info, size, master, expected) {
    validateVtf(bytes, info, size, master.sha256);
    for (const field of ['source', 'version', 'license']) assert.equal(info[field], master[field], field);
    // The smaller VTF payloads must match the corresponding mips of the freshly
    // reconstructed 4K export. Header dimensions and mip counts differ by tier.
    assert(bytes.subarray(80).equals(expected.subarray(80, bytes.length)), 'pixels differ from master');
}

function checkMaterial(text, pbr, uvScale) {
    const params = new Map();
    const legacy = text.replace(/"(\$pbr[a-z]+|\$basetexturetransform)"\s+"([^"]+)"/gi, (_, name, value) => {
        name = name.toLowerCase();
        assert(!params.has(name), 'duplicate PBR field');
        params.set(name, value);
        return '';
    });
    assert.deepEqual(material(legacy), { base, surface: 'concrete' });
    assert.equal(params.get('$basetexturetransform'), 'center 0 0 scale ' + uvScale.join(' ') +
        ' rotate 0 translate 0 0', 'incorrect UV scale');
    params.delete('$basetexturetransform');
    assert.deepEqual(Object.fromEntries(params), pbr ? {
        $pbrversion: '1', $pbrbasecolor: base, $pbrroughness: '0.68', $pbrmetallic: '0', $pbrprobe: probe
    } : {});
}

function readFixture(file, pbr, uvScale) {
    const remaining = new Set([texture, key]);
    const entries = new Map();
    // indexVpk checks CRC and calls has for every entry, including duplicates.
    indexVpk(file, { has(name) {
        assert(remaining.delete(name), 'unexpected or duplicate VPK entry ' + name);
        return true;
    } }, entries);
    assert.equal(remaining.size, 0, 'missing VPK entry');
    for (const entry of entries.values()) assert.equal(entry.source, file, 'external VPK archive');
    checkMaterial(entries.get(key).data.toString('utf8'), pbr, uvScale);
    return entries.get(texture).data;
}

function audit() {
    const dir = path.join(perf, 'concrete');
    const master = json(path.join(dir, 'master.json'));
    const rgb = fs.readFileSync(path.join(dir, 'master.rgb'));
    assert.equal(master.source, 'scripts/concrete-master.cjs');
    assert.equal(master.generatorSha256, hash(fs.readFileSync(path.join(__dirname, 'concrete-master.cjs'))));
    assert(master.license && master.version);
    assert.deepEqual([master.width, master.height, master.format, master.colorSpace, master.origin],
        [4096, 4096, 'RGB8', 'sRGB', 'top-left']);
    assert.equal(hash(rgb), master.sha256, 'master digest mismatch');
    const expected = buildVtf(rgb, 4096);
    const stock = new Map();
    for (const file of sources) indexVpk(file, new Set([key, texture]), stock);
    const bsp = sources.map(file => path.join(path.dirname(file), 'maps', map + '.bsp')).find(fs.existsSync);
    assert(bsp, 'missing streets BSP');
    const inputs = mapInputs(bsp);
    assert(inputs.direct.has(key) && !inputs.embedded.has(key) && !inputs.embedded.has(texture),
        'missing or overridden courtyard material');
    for (const size of [1024, 2048, 4096]) {
        const tier = size / 1024 + 'k';
        const info = json(path.join(dir, tier + '.json'));
        const bytes = fs.readFileSync(path.join(dir, tier + '.vtf'));
        checkTier(bytes, info, size, master, expected);
        for (const mode of ['base', 'pbr']) {
            const pbr = mode === 'pbr', variant = 'world-' + tier + '-' + mode;
            const folder = path.join(perf, 'fixtures', 'pbr-' + variant);
            const file = path.join(folder, 'pak01_dir.vpk');
            const manifest = json(path.join(folder, 'manifest.json'));
            assert.equal(manifest.variant, variant);
            assert.equal(manifest.version, 1);
            assert.equal(manifest.sha256, hash(fs.readFileSync(file)), variant + ' package digest');
            assert.equal(manifest.map, map);
            assert.equal(manifest.bsp, bsp);
            assert.deepEqual(manifest.sources, sources);
            assert.deepEqual(manifest.overlays, [], 'unexpected overlay');
            const uvScale = [16, 18].map(offset => size / stock.get(texture).data.readUInt16LE(offset));
            assert.deepEqual(manifest.texture, { ...info, name: texture, uvScale });
            const dependencies = [key, texture].map(name => {
                const item = stock.get(name);
                return { name, source: item.source, crc32: item.crc, bytes: item.data.length };
            });
            const row = { key, base, dependencies };
            if (pbr) {
                Object.assign(row, { metallic: 0, roughness: 0.68, probe });
                for (const suffix of ['.vtf', '.hdr.vtf']) {
                    const item = inputs.embedded.get('materials/' + probe + suffix);
                    assert(item && item.bytes > 0, 'missing BSP probe');
                    dependencies.push(item);
                }
            }
            assert.deepEqual(manifest.records, [row]);
            assert(readFixture(file, pbr, uvScale).equals(bytes), variant + ' packed pixels differ');
            console.log(variant, info.mips, 'mips', info.sha256);
        }
    }
}

if (require.main === module) audit();
module.exports = { checkTier, checkMaterial, readFixture };
