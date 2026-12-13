'use strict';

// Offline only. Read one authored USDA override layer. No composition, shader
// execution or guessing a Source material name from a Remix texture hash.
const fs = require('node:fs');
const path = require('node:path');
const { createHash } = require('node:crypto');
const { crc32 } = require('node:zlib');
const { strict: check } = require('node:assert');

const sha = data => createHash('sha256').update(data).digest('hex');
const outputs = path.resolve(__dirname, '../build/perf/import-pbr');
const inputs = new Map([
    ['asset diffuse_texture', 'albedo'], ['asset normalmap_texture', 'normal'],
    ['asset reflectionroughness_texture', 'roughness'], ['float reflection_roughness_constant', 'fallback'],
    ['float metallic_constant', 'metallic']
]);

function overrides(text) {
    const lines = text.replace(/\r/g, '').split('\n').map(line => line.trim()).filter(Boolean);
    let i = 0;
    function expect(value) {
        check(lines[i] === value, 'Expected ' + value + ', got ' + lines[i]);
        i++;
    }
    expect('#usda 1.0');
    if (lines[i] === '(') {
        expect('(');
        expect('upAxis = "Z"');
        expect(')');
    }
    expect('over "RootNode"');
    expect('{');
    expect('over "Looks"');
    expect('{');
    const result = new Map();
    while (lines[i] !== '}') {
        const match = /^over "(mat_[0-9a-fA-F]+)"$/.exec(lines[i++]);
        check(match && !result.has(match[1]), 'Invalid or duplicate material at ' + lines[i - 1]);
        const entry = { fields: {}, issues: [] };
        result.set(match[1], entry);
        expect('{');
        expect('over "Shader"');
        expect('{');
        while (lines[i] !== '}') {
            const line = lines[i++];
            check(line && !/[{}]/.test(line), 'Unsupported nested USDA syntax');
            const attr = /^(\w+) inputs:(\w+) = (.+?)(?: \()?$/.exec(line);
            const field = attr && inputs.get(attr[1] + ' ' + attr[2]);
            if (!field) entry.issues.push('unsupported: ' + line);
            else if (Object.hasOwn(entry.fields, field)) entry.issues.push('duplicate: ' + field);
            else if (attr[1] === 'asset' && /^@[^@]+\.dds@$/i.test(attr[3])) entry.fields[field] = attr[3].slice(1, -1);
            else if (attr[1] === 'float' && /^[+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?$/i.test(attr[3]) &&
                     +attr[3] >= 0 && +attr[3] <= 1) entry.fields[field] = +attr[3];
            else entry.issues.push('invalid: ' + line);
            if (line.endsWith(' (')) {
                while (lines[i] !== ')') {
                    const meta = lines[i++];
                    check(meta, 'Unclosed metadata');
                    if (meta.startsWith('doc = """')) {
                        let last = meta;
                        while (!last.endsWith('"""')) {
                            last = lines[i++];
                            check(last, 'Unclosed documentation');
                        }
                    } else if (!/^(?:colorSpace = "auto"|renderType = "texture_2d"|(?:displayGroup|displayName|doc) = "[^"]*"|hidden = (?:false|true)|customData = \{|dictionary range = \{|\}|asset default = @@|float (?:default|min|max) = [-.\de+]+)$/.test(meta)) {
                        entry.issues.push('unsupported metadata: ' + meta);
                    }
                }
                expect(')');
            }
        }
        expect('}');
        expect('}');
    }
    expect('}');
    expect('}');
    check(i === lines.length, 'Unexpected USDA content after Looks');
    return result;
}

function layout(data, channel) {
    const word = n => data.readUInt32LE(n);
    check(data.length >= 128 && data.length <= 358 * 1024 ** 2 && word(0) === 0x20534444 &&
        word(4) === 124 && (word(8) & 0x801007) === 0x1007 && word(24) <= 1 &&
        word(76) === 32 && (word(80) & 4) && (word(108) & 4096) && !(word(112) & 0x20fe00), 'Invalid 2D DDS');
    const width = word(16), height = word(12), levels = word(8) & 0x20000 ? word(28) : 1;
    check(width && height && Math.max(width, height) <= 16384 && !((width | height) % 4) &&
        levels && word(28) <= levels && levels <= 1 + Math.floor(Math.log2(Math.max(width, height))), 'Invalid dimensions/mips');
    const code = data.toString('latin1', 84, 88);
    let offset = 128, format = { ATI1: 80, BC4U: 80, ATI2: 83, BC5U: 83 }[code];
    if (code === 'DX10') {
        check(data.length >= 148 && word(132) === 3 && !(word(136) & 4) && word(140) === 1, 'Array/cube DDS');
        format = word(128);
        offset = 148;
    }
    check(({ albedo: [98, 99], normal: [83], roughness: [80], orm: [98], detail: [98] })[channel].includes(format),
        'Unexpected DDS format for ' + channel);
    for (let n = 0; n < levels; n++) {
        const blocks = v => Math.ceil(Math.max(1, v >> n) / 4);
        const bytes = blocks(width) * blocks(height) * (format === 80 ? 8 : 16);
        if (!n && word(8) & 0x80000) check(word(20) === bytes, 'Invalid DDS linear size');
        offset += bytes;
    }
    check(offset === data.length, 'DDS mip length mismatch');
    return { width, height, levels, format, sha256: sha(data) };
}

function sourceDigest(material, records) {
    check(Array.isArray(records) && records.length >= 2 && records[0].path === 'materials/' + material + '.vmt'
        && records.some(r => r.path.endsWith('.vtf')), 'Expected ordered PBR_SOURCE dependencies');
    let crc = 0;
    for (const { path, source, crc: hex } of records) {
        check(/^materials\/[a-z0-9_./-]+\.(?:vmt|vtf)$/.test(path) && !path.includes('..') && typeof source === 'string' &&
            source && source === source.toLowerCase() && !/[\\\r\n]/.test(source) &&
            typeof hex === 'string' && /^[0-9a-f]{8}$/.test(hex), 'Invalid PBR_SOURCE record');
        crc = crc32(Buffer.from([path, source, hex, ''].join('\n')), crc);
    }
    return 'crc32:' + crc.toString(16).padStart(8, '0');
}

function readAsset(root, file) {
    check(typeof file === 'string' && !path.isAbsolute(file) && !file.includes(':') &&
        !file.split(/[\\/]/).includes('..'), 'Invalid asset path');
    const full = fs.realpathSync(path.join(root, file));
    const relative = path.relative(root, full);
    check(!relative.startsWith('..') && !path.isAbsolute(relative) && fs.statSync(full).size <= 358 * 1024 ** 2,
        'Invalid asset location or size');
    return fs.readFileSync(full);
}

function build(root, config, out) {
    root = fs.realpathSync(root);
    const layer = config.layer && readAsset(root, config.layer);
    const source = layer ? overrides(layer.toString('utf8')) : new Map();
    const report = { revision: config.revision, layer: config.layer, layerSha256: layer && sha(layer),
        imported: [], skipped: [] };
    const rows = config.materials;
    check(Array.isArray(rows) && rows.every(r => r && typeof r === 'object') &&
        typeof config.revision === 'string' && config.revision, 'Missing revision or materials');
    fs.mkdirSync(out);
    const kv = ['"Materials"', '{', '    "version" "1"'];
    const layerRoot = layer && fs.realpathSync(path.join(root, path.dirname(config.layer)));
    for (const [id, entry] of source) {
        if (rows.some(r => r.id === id)) continue;
        const skipped = { id, reason: 'unmapped', ...entry };
        if (config.audit === true) {
            skipped.maps = {};
            if (!entry.fields.albedo) skipped.issues.push('missing albedo');
            for (const [channel, file] of Object.entries(entry.fields)) {
                if (typeof file !== 'string') continue;
                try {
                    skipped.maps[channel] = layout(readAsset(layerRoot, file), channel);
                } catch (error) {
                    skipped.issues.push(channel + ': ' + error.message);
                }
            }
        }
        report.skipped.push(skipped);
    }
    for (const row of rows) {
        const { material, id, dependencies } = row;
        try {
            check(typeof material === 'string' && /^[a-z0-9_-]+(?:\/[a-z0-9_-]+)*$/.test(material) &&
                material !== 'version' && material.length < 240, 'Invalid material');
            check(rows.filter(r => r.material === material).length === 1, 'Duplicate target');
            check(Object.keys(row).every(k => ['id','material','dependencies','fields'].includes(k)), 'Unknown mapping field');
            const source_digest = sourceDigest(material, dependencies);
            const values = { source_digest };
            let fields;
            if (id !== undefined) {
                check(!Object.hasOwn(row, 'fields') && source.has(id), 'Unknown or ambiguous USD mapping');
                const entry = source.get(id);
                check(!entry.issues.length, entry.issues.join(', '));
                fields = { ...entry.fields };
                if (fields.fallback !== undefined) {
                    fields.roughness ??= fields.fallback;
                    delete fields.fallback;
                }
            } else fields = row.fields;
            check(fields && !(fields.orm && fields.roughness !== undefined), 'Missing fields or conflicting roughness');
            if (Object.hasOwn(fields, 'original_albedo')) {
                check(fields.original_albedo === 1 && !Object.hasOwn(fields, 'albedo') &&
                    ['normal','roughness','metallic','orm','detail'].some(k => Object.hasOwn(fields, k)),
                    'Invalid original albedo selection or missing enhancement');
                values.original_albedo = 1;
            } else check(fields.albedo, 'Missing albedo');
            const maps = {}, copies = [];
            for (const [channel, value] of Object.entries(fields)) {
                if (channel === 'original_albedo') continue;
                if (channel === 'probe') {
                    check(typeof value === 'string' && /^[a-z0-9_-]+(?:\/[a-z0-9_-]+)*$/.test(value) &&
                        value !== 'env_cubemap' && value.length < 240, 'Invalid probe');
                    values[channel] = value;
                } else if (channel === 'detail_scale' || channel === 'detail_factor') {
                    check(fields.detail && Number.isFinite(value) &&
                        (channel === 'detail_scale' ? value > 0 && value <= 16384 : value >= 0 && value <= 1), 'Invalid detail parameter');
                    values[channel] = value;
                } else if (['roughness', 'metallic'].includes(channel) && typeof value === 'number') {
                    check(value >= 0 && value <= 1, 'Scalar outside [0,1]');
                    values[channel] = value;
                } else {
                    check(['albedo', 'normal', 'roughness', 'orm', 'detail'].includes(channel) &&
                        typeof value === 'string' && /\.dds$/i.test(value), 'Unsupported channel: ' + channel);
                    check(channel !== 'normal' || !/\.n\.rtex\.dds$/i.test(value),
                        'Remix normals require offline conversion to BC5 XY');
                    const data = readAsset(id ? layerRoot : root, value);
                    const info = layout(data, channel);
                    maps[channel] = { file: value, ...info };
                    values[channel] = info.sha256 + '.dds';
                    copies.push([values[channel], data]);
                }
            }
            for (const [name, data] of copies) fs.writeFileSync(path.join(out, name), data);
            kv.push('    "' + material + '"', '    {', ...Object.entries(values).map(([k, v]) =>
                '        "' + k + '" "' + v + '"'), '    }');
            report.imported.push({ material, id, dependencies, values, maps, authored: source.get(id)?.fields });
        } catch (error) {
            report.skipped.push({ material, id, reason: error.message });
        }
    }
    fs.writeFileSync(path.join(out, 'materials.kv'), kv.join('\n') + '\n}\n');
    fs.writeFileSync(path.join(out, 'report.json'), JSON.stringify(report, null, 2) + '\n');
    return report;
}

if (require.main === module) {
    const [, , file, run] = process.argv;
    check(/^[a-z0-9][a-z0-9-]{0,48}$/.test(run || ''), 'Usage: node scripts/import-pbr.cjs mapping.json run-name');
    for (const dir of [path.dirname(path.dirname(outputs)), path.dirname(outputs), outputs]) {
        if (!fs.existsSync(dir)) fs.mkdirSync(dir);
        check(fs.realpathSync(dir) === dir, 'Linked output directory');
    }
    const config = JSON.parse(fs.readFileSync(file, 'utf8'));
    const result = build(path.dirname(file), config, path.join(outputs, run));
    console.log(run, 'imported', result.imported.length, 'skipped', result.skipped.length);
    if (result.imported.length !== config.materials.length) process.exitCode = 1;
}
module.exports = { build, layout, overrides, sourceDigest };
