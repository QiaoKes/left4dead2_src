'use strict';
const { test } = require('node:test');
const assert = require('node:assert/strict');
const {entityLump,mannequinInputs,modelInputs} = require('../../scripts/check-c1-sources.cjs');

function patch(text) {
    const bytes = Buffer.from(text+'\0','latin1');
    const header = Buffer.alloc(20);
    header.writeUInt32LE(20);
    header.writeUInt32LE(bytes.length,12);
    return Buffer.concat([header,bytes]);
}

test('missing template member is distinct from missing setup, even with duplicate output keys',()=>{
    const setup = '@template_mannequin_setup_female';
    const data = patch([
        '{"classname" "point_template" "targetname" "@template_mannequin1" "Template03" "constraints_mannequin1"}',
        '{"classname" "point_template" "targetname" "'+setup+'" "OnEntitySpawned" "!self\x1bKill\x1b\x1b1\x1b-1"}',
        '{"classname" "env_entity_maker" "EntityTemplate" "'+setup+'" "OnEntitySpawned" "'+setup+'\x1bForceSpawn\x1b\x1b0\x1b-1" "OnEntitySpawned" "another"}'
    ].join('\r'));
    const {entities} = entityLump(data,true);
    const {memberCount,setups} = mannequinInputs(entities);
    assert.equal(memberCount,0);
    assert.equal(setups[0].present,true);
    assert.equal(setups[0].forceSpawn,1);
    assert.equal(setups[0].killAfterSecond,true);
    assert.equal(setups[1].present,false);
});

test('rejects partial LMP, wrong lump ID and incomplete entity records',()=>{
    const valid = patch('{"classname" "worldspawn"}');
    assert.throws(()=>entityLump(valid.subarray(0,-1),true),/extent/);
    valid.writeUInt32LE(1,4);
    assert.throws(()=>entityLump(valid,true),/entity LMP/);
    assert.throws(()=>entityLump(patch('{"classname" "worldspawn"'),true),/Incomplete/);
});

test('MDL follower names only match actual bone table records',()=>{
    const data = Buffer.alloc(640);
    data.write('IDST');
    for (const [offset,value] of [[4,49],[76,640],[156,1],[160,320],[312,560],[316,64],[320,220]])
        data.writeUInt32LE(value,offset);
    data.write('joint12',540);
    data.write('bone_followers { "bone" "joint27" }',560);
    assert.deepEqual(modelInputs(data).missing,['joint27']);
    data.write('joint27',540);
    assert.deepEqual(modelInputs(data).missing,[]);
    assert.throws(()=>modelInputs(data.subarray(0,-1)),/Truncated/);
    data.writeUInt32LE(99,156);
    assert.throws(()=>modelInputs(data),/extent/);
});
