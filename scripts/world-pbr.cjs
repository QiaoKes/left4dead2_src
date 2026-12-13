'use strict';

// Offline pilot only. Resolve the five stock packs in gameinfo order and
// reject overrides rather than building a stock fixture over a user skin.
const fs = require('node:fs');
const path = require('node:path');
const { crc32 } = require('node:zlib');
const { createHash } = require('node:crypto');
const { execFileSync } = require('node:child_process');
const { strict: assert } = require('node:assert');
const repo = path.resolve(__dirname, '..');
const folders = ['update', 'left4dead2_dlc3', 'left4dead2_dlc2', 'left4dead2_dlc1', 'left4dead2'];
const courtyard = 'materials/concrete/concrete_floor_02.vmt';
const digest = data => createHash('sha256').update(data).digest('hex');

function read(file, offset, length) {
    const fd = fs.openSync(file, 'r');
    try {
        assert(offset + length <= fs.fstatSync(fd).size, 'Truncated ' + file);
        const data = Buffer.alloc(length);
        assert.equal(fs.readSync(fd, data, 0, length, offset), length);
        return data;
    } finally { fs.closeSync(fd); }
}

function indexVpk(file, wanted, index) {
    const header = read(file, 0, 12);
    assert.equal(header.readUInt32LE(0), 0x55aa1234, file);
    const version = header.readUInt32LE(4);
    assert([1, 2].includes(version), file);
    const start = version === 1 ? 12 : 28;
    const tree = read(file, start, header.readUInt32LE(8));
    let cursor = 0;
    function token() {
        const end = tree.indexOf(0, cursor);
        assert(end >= cursor, 'Unterminated VPK name');
        const result = tree.toString('utf8', cursor, end).toLowerCase();
        cursor = end + 1;
        return result;
    }
    for (let ext; ext = token();) {
        for (let dir; dir = token();) {
            for (let name; name = token();) {
                const key = (dir === ' ' ? '' : dir + '/') + name + '.' + ext;
                const crc = tree.readUInt32LE(cursor);
                const preload = tree.readUInt16LE(cursor + 4);
                const part = tree.readUInt16LE(cursor + 6);
                const offset = tree.readUInt32LE(cursor + 8);
                const size = tree.readUInt32LE(cursor + 12);
                assert.equal(tree.readUInt16LE(cursor + 16), 0xffff);
                cursor += 18 + preload;
                assert(cursor <= tree.length);
                if (!wanted.has(key) || index.has(key)) continue;
                const prefix = tree.subarray(cursor - preload, cursor);
                const embedded = part === 0x7fff;
                const source = embedded ? file : file.replace(/_dir\.vpk$/i, '_' + String(part).padStart(3, '0') + '.vpk');
                assert(embedded || source !== file || !size, 'Missing split archive name');
                const data = size ? Buffer.concat([prefix, read(source, offset + (embedded ? start + tree.length : 0), size)]) : prefix;
                assert.equal(crc32(data), crc, key);
                index.set(key, { source, crc, data });
            }
        }
    }
    assert.equal(cursor, tree.length);
}

// Only direct BSP references are eligible. A map-local replacement of
// either dependency blocks generation even if the stock CRC still matches.
function mapInputs(file) {
    const header = read(file, 0, 1036);
    assert.equal(header.toString('ascii', 0, 4), 'VBSP');
    assert.equal(header.readUInt32LE(4), 21);
    function lump(id) {
        const p = 12 + id * 16;
        const bytes = read(file, header.readUInt32LE(p), header.readUInt32LE(p + 4));
        assert.notEqual(bytes.toString('ascii', 0, 4), 'LZMA');
        return bytes;
    }
    const names = lump(43), offsets = lump(44), zip = lump(40);
    const direct = new Set(), embedded = new Map();
    for (let i = 0; i < offsets.length; i += 4) {
        const begin = offsets.readUInt32LE(i), end = names.indexOf(0, begin);
        assert(end >= begin);
        direct.add('materials/' + names.toString('utf8', begin, end).toLowerCase().replaceAll('\\', '/') + '.vmt');
    }
    const end = zip.lastIndexOf(Buffer.from('PK\x05\x06', 'latin1'));
    assert(end >= 0 && end + 22 + zip.readUInt16LE(end + 20) === zip.length);
    let cursor = zip.readUInt32LE(end + 16);
    for (let i = 0; i < zip.readUInt16LE(end + 10); i++) {
        assert.equal(zip.readUInt32LE(cursor), 0x02014b50);
        const length = zip.readUInt16LE(cursor + 28);
        const name = zip.toString('utf8', cursor + 46, cursor + 46 + length).toLowerCase().replaceAll('\\', '/');
        embedded.set(name, { name, source: file, crc32: zip.readUInt32LE(cursor + 16), bytes: zip.readUInt32LE(cursor + 24) });
        cursor += 46 + length + zip.readUInt16LE(cursor + 30) + zip.readUInt16LE(cursor + 32);
        assert(cursor <= end);
    }
    return { direct, embedded };
}

function material(text) {
    // Deliberately narrow grammar. Reject Patch, duplicate keys, nested
    // objects, conditional fields and any unreviewed shading parameters.
    const match = /^\s*(?:LightmappedGeneric|"LightmappedGeneric")\s*\{([^{}]*)\}\s*$/i.exec(text);
    if (!match) throw Error('unsupported shader or block');
    const fields = {};
    const pair = /\s*(?:"([^"]+)"|([^\s"]+))\s+(?:"([^"]+)"|([^\s"]+))/y;
    const body = match[1].trim();
    while (pair.lastIndex < body.length) {
        const item = pair.exec(body);
        if (!item) throw Error('invalid parameter');
        const key = (item[1] || item[2]).toLowerCase();
        if (!['$basetexture', '$surfaceprop', '%keywords'].includes(key) || key in fields)
            throw Error('unsupported or duplicate ' + key);
        fields[key] = item[3] || item[4];
    }
    const base = fields.$basetexture?.toLowerCase().replaceAll('\\', '/');
    if (!base || !/^[a-z0-9_-]+(?:\/[a-z0-9_-]+)+$/.test(base)) throw Error('invalid base path');
    return { base, surface: fields.$surfaceprop?.toLowerCase() };
}

function fixtureTexture(rgb) {
    const data = Buffer.alloc(144);
    data.write('VTF\0');
    for (const [at, value] of [[4, 7], [8, 2], [12, 80], [20, 0x300], [57, 0xffffffff]])
        data.writeUInt32LE(value, at);
    data[16] = data[18] = 4;
    data[24] = data[56] = data[63] = 1;
    data.writeFloatLE(1, 48);
    data.fill(Buffer.from([...rgb, 255]), 80);
    return data;
}

function decide(key, inputs, stock, overrides) {
    const entry = stock.get(key);
    const record = { key, dependencies: [] };
    function dependency(name) {
        const item = stock.get(name);
        if (!item) throw Error('missing ' + name);
        record.dependencies.push({ name, source: item.source, crc32: item.crc, bytes: item.data.length });
        if (inputs.embedded.has(name)) throw Error('BSP override ' + name);
        if (overrides.has(name)) throw Error('override ' + name + ' in ' + overrides.get(name).source);
        return item.data;
    }
    try {
        if (!inputs.direct.has(key)) throw Error('no direct BSP reference');
        dependency(key);
        const { base, surface } = material(entry.data.toString('utf8'));
        const data = dependency('materials/' + base + '.vtf');
        if (data.length < 80 || data.toString('ascii', 0, 4) !== 'VTF\0' || data.readUInt32LE(4) !== 7 ||
            !data.readUInt16LE(16) || !data.readUInt16LE(18) || data.readUInt16LE(24) !== 1 ||
            data.readUInt32LE(20) & 0x4000 || data.readUInt16LE(63) > 1) throw Error('unsupported texture');
        const roughness = new Map([['concrete', 0.68], ['wood', 0.54], ['tile', 0.32], ['rubber', 0.8]]).get(surface);
        if (!roughness) throw Error('review surface ' + surface);
        Object.assign(record, { base, roughness, metallic: 0 });
    } catch (error) { record.skip = error.message; }
    return record;
}

function concreteVariants(dir, floor, stock) {
    assert(floor && !floor.skip && floor.key === courtyard && floor.probe, 'Ineligible courtyard');
    const { validateVtf } = require('./concrete-vtf.cjs');
    const json = stem => JSON.parse(fs.readFileSync(path.join(dir, stem + '.json'), 'utf8'));
    const master = json('master');
    assert.equal(master.width, 4096);
    assert.equal(master.height, 4096);
    const rgb = fs.readFileSync(path.join(dir, 'master.rgb'));
    assert.equal(rgb.length, 4096 * 4096 * 3);
    assert.equal(digest(rgb), master.sha256, 'Master SHA-256 mismatch');
    // Validate all three tiers before replacing the first fixture. Both variants
    // at a tier use the exact same bytes, even if an export is rerun mid-build.
    return [1, 2, 4].flatMap(k => {
        const tier = k + 'k';
        const data = fs.readFileSync(path.join(dir, tier + '.vtf'));
        const metadata = json(tier);
        validateVtf(data, metadata, k * 1024, master.sha256);
        for (const field of ['source', 'license', 'version']) {
            assert(master[field] != null && master[field] !== '', 'Missing ' + field);
            assert.deepEqual(metadata[field], master[field], tier + ' ' + field);
        }
        const name = 'materials/' + floor.base + '.vtf';
        // BSP coordinates are normalized using the replacement mapping dimensions.
        const original = stock.get(name).data;
        const uvScale = [metadata.width / original.readUInt16LE(16), metadata.height / original.readUInt16LE(18)];
        const texture = { ...metadata, name, uvScale };
        return ['base', 'pbr'].map(mode => ({
            variant: 'world-' + tier + '-' + mode, data, texture, baseOnly: mode === 'base'
        }));
    });
}

function verifyConcrete(file, floor, texture, baseOnly) {
    const index = new Map();
    indexVpk(file, new Set([texture.name, floor.key]), index);
    assert(index.has(texture.name), 'Missing courtyard texture in ' + file);
    assert.equal(digest(index.get(texture.name).data), texture.sha256, 'Packed texture SHA-256 mismatch');
    assert(index.has(floor.key), 'Missing courtyard VMT');
    const text = index.get(floor.key).data.toString('utf8');
    assert(text.includes('"$basetexturetransform" "center 0 0 scale ' + texture.uvScale.join(' ') +
        ' rotate 0 translate 0 0"'), 'Incorrect UV scale');
    assert.equal(/\$pbr/i.test(text), !baseOnly, 'Incorrect material variant in ' + file);
    if (!baseOnly) {
        assert(text.includes('"$pbrbasecolor" "' + floor.base + '"'), 'Wrong PBR base');
        assert(text.includes('"$pbrprobe" "' + floor.probe + '"'), 'Wrong PBR probe');
    }
}

function generate(game, overlays, preview, concrete) {
    const csv = fs.readFileSync(path.join(repo, 'docs/pbr-first-pass.csv'), 'utf8');
    const keys = concrete ? [courtyard] : [...csv.matchAll(/^"A [^"]+","(materials\/[a-z0-9_/-]+\.vmt)",/gm)].map(m => m[1]);
    assert(keys.length && keys.length === new Set(keys).size);
    const stock = new Map(), overrides = new Map();
    const sources = folders.map(folder => path.join(game, folder, 'pak01_dir.vpk'));
    const textures = new Set();
    for (const file of sources) indexVpk(file, new Set(keys), stock);
    for (const { data } of stock.values()) {
        try { textures.add('materials/' + material(data.toString('utf8')).base + '.vtf'); }
        catch { /* recorded by decide */ }
    }
    for (const file of sources) indexVpk(file, textures, stock);
    // This fixture is specific to the courtyard at the start of Streets.
    // Never infer a BSP probe from the last model drawn by the renderer.
    const probe = 'maps/c1m2_streets/c2432_5120_489';
    const cubes = ['materials/' + probe + '.vtf', 'materials/' + probe + '.hdr.vtf'];
    for (const file of overlays) indexVpk(file, new Set([...keys, ...textures, ...cubes]), overrides);
    const map = 'c1m2_streets';
    const bsp = folders.map(dir => path.join(game, dir, 'maps', map + '.bsp')).find(fs.existsSync);
    assert(bsp, 'Missing ' + map);
    const inputs = mapInputs(bsp);
    const records = keys.map(key => decide(key, inputs, stock, overrides));
    const floor = records.find(row => row.key === courtyard);
    if (floor && !floor.skip) {
        if (cubes.some(name => !inputs.embedded.has(name) || overrides.has(name))) {
            floor.skip = 'missing or overridden courtyard probe';
        } else {
            floor.probe = probe;
            floor.dependencies.push(...cubes.map(name => inputs.embedded.get(name)));
        }
    }
    const accepted = records.filter(row => !row.skip);
    console.log(records.map(r => r.key + ' ' + (r.skip || r.roughness)).join('\n'));
    console.log(`Eligible ${accepted.length}/${keys.length}`);
    if (preview && (!concrete || !accepted.length)) return;
    assert(accepted.length, 'No eligible materials. Do not mount older fixtures.');
    const variants = concrete ? concreteVariants(path.join(repo, 'build/perf/concrete'), floor, stock) :
        ['world', 'world-gray', 'world-vtf'].map(variant => ({ variant }));
    if (preview) return;
    const output = path.join(repo, 'build/perf/fixtures');
    for (const { variant, texture, data, baseOnly } of variants) {
        const name = 'pbr-' + variant;
        const stage = fs.mkdtempSync(path.join(require('node:os').tmpdir(), 'l4d2-world-'));
        function write(key, data) {
            const file = path.join(stage, key);
            fs.mkdirSync(path.dirname(file), { recursive: true });
            fs.writeFileSync(file, data);
        }
        try {
            const gray = variant === 'world-gray';
            if (texture) write(texture.name, data);
            if (gray) write('materials/test/world_gray.vtf', fixtureTexture([188, 188, 188]));
            for (const { key, base, roughness, probe } of accepted) {
                if (variant === 'world-vtf') {
                    write('materials/' + base + '.vtf', fixtureTexture([40, 170, 205]));
                    continue;
                }
                const fields = baseOnly ? {} : { $pbrversion: 1, $pbrbasecolor: gray ? 'test/world_gray' : base,
                    $pbrroughness: gray ? 0.2 : roughness, $pbrmetallic: gray && probe ? 1 : 0 };
                if (probe && !baseOnly) fields.$pbrprobe = probe;
                if (texture) fields.$basetexturetransform = 'center 0 0 scale ' + texture.uvScale.join(' ') +
                    ' rotate 0 translate 0 0';
                const extra = Object.entries(fields).map(([k, v]) => '    "' + k + '" "' + v + '"').join('\n');
                write(key, stock.get(key).data.toString('utf8').trimEnd().slice(0, -1).trimEnd() + '\n' + extra + '\n}\n');
            }
            execFileSync('pwsh', ['-NoProfile', '-File', path.join(repo, 'tests/runtime/new-fixture-vpk.ps1'),
                '-Name', name, '-Source', stage], { stdio: 'inherit' });
            const packagePath = path.join(output, name, 'pak01_dir.vpk');
            const sha256 = digest(fs.readFileSync(packagePath));
            const manifest = { version: 1, variant, sha256, bsp, sources, overlays, records };
            if (texture) {
                verifyConcrete(packagePath, floor, texture, baseOnly);
                Object.assign(manifest, { map, texture });
                if (baseOnly) manifest.records = [{ key: floor.key, base: floor.base,
                    dependencies: floor.dependencies.filter(item => item.source !== bsp) }];
            }
            fs.writeFileSync(path.join(output, name, 'manifest.json'), JSON.stringify(manifest, null, 2) + '\n');
        } finally { fs.rmSync(stage, { recursive: true }); }
    }
}

if (require.main === module) {
    const args = process.argv.slice(2);
    const overlays = args.filter(arg => arg !== '--preview' && arg !== '--concrete');
    generate(path.join(repo, 'build/windows/x64/release/game'), overlays, args.includes('--preview'), args.includes('--concrete'));
}
module.exports = { material, decide, indexVpk, mapInputs, fixtureTexture, verifyConcrete };
