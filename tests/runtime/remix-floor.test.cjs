'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const {mapping} = require('../../scripts/remix-floor.cjs');
const target = 'concrete/concrete_floor_10';
const vmt = 'materials/' + target + '.vmt', vtf = 'materials/' + target + '.vtf';
const hash = '717B3F9174312EB4';

function fixture() {
    const audit = {revision:'723bfb0f129a76c2a916444cf6e56dc3e082d288', targets:{[hash]:['hq_world.usda']},
        matches:[{hash, method:'xxh3_64', mip:0, vtf, crc:'24206a42', baseReferences:[vmt]}]};
    const map = {direct:new Set([vmt]), embedded:new Map()};
    const source = 'left4dead2/pak01_007.vpk';
    const entries = new Map([[vmt, {source, crc:0x635dacd5,
        data:Buffer.from('LightmappedGeneric { "$basetexture" "' + target + '" }')}],
        [vtf, {source, crc:0x24206a42}]]);
    return [audit,map,entries];
}
test('Reviewed floor uses the original VMT then VTF and the logical archive', () => {
    const row = mapping(...fixture()).materials[0];
    assert.equal(row.material, target);
    assert.deepEqual(row.dependencies.map(x => x.path), [vmt,vtf]);
    assert(row.dependencies.every(x => x.source === 'left4dead2/pak01_dir.vpk'));
});
test('Reject an additional layer, ambiguous texture, shared base or a changed digest', () => {
    for (const mutate of [
        a => a.targets[hash].push('z_temp.usda'), a => a.matches.push(a.matches[0]),
        a => a.matches[0].baseReferences.push('other.vmt'), a => a.matches[0].crc = '00000000'
    ]) {
        const args = fixture();
        mutate(args[0]);
        assert.throws(() => mapping(...args));
    }
});
test('Do not cover embedded resources or a changed original material', () => {
    for (const key of [vmt,vtf]) {
        const args = fixture();
        args[1].embedded.set(key, {});
        assert.throws(() => mapping(...args), /Map override/);
    }
    const args = fixture();
    args[2].get(vmt).data = Buffer.from('LightmappedGeneric { $basetexture concrete/concrete_floor_02 }');
    assert.throws(() => mapping(...args));
});
