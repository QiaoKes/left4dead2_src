'use strict';
// Independent material-only controls. Never modify an installed preview.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {build, sourceDigest} = require('./import-pbr.cjs');
const material = 'models/props_downtown/hanging_robe';
const variants = {
    scalar: [0.355, 0.21499999],
    dielectric: [0.355, 0],
    cloth: [0.72, 0]
};

function config(mode, row) {
    assert(Object.hasOwn(variants, mode));
    assert.equal(row.material, material);
    assert.deepEqual(row.values, {source_digest:'crc32:dc882bb2', original_albedo:1, roughness:0.355, metallic:0.21499999});
    assert.equal(sourceDigest(material, row.dependencies), row.values.source_digest);
    const [roughness, metallic] = variants[mode];
    return {revision:'robe-'+mode+'-v1', materials:[{material, dependencies:row.dependencies,
        fields:{original_albedo:1, roughness, metallic}}]};
}

if (require.main===module) {
    const [source, out, mode] = process.argv.slice(2);
    const row = JSON.parse(fs.readFileSync(path.join(source,'report.json'),'utf8')).imported.find(r=>r.material===material);
    const plan = config(mode, row);
    const result = build(source, plan, out);
    assert.deepEqual(result.skipped, []);
    assert.equal(result.imported.length, 1);
    assert.deepEqual(result.imported[0].values, {source_digest:row.values.source_digest,...plan.materials[0].fields});
}
module.exports = {config};
