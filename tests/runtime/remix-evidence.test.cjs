'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const {inspect} = require('../../scripts/remix-evidence.cjs');
const {sourceDigest} = require('../../scripts/import-pbr.cjs');

const material = 'buildings/carpet004';
const dependencies = ['vmt','vtf'].map((ext,i)=>({path:'materials/'+material+'.'+ext,
    source:'left4dead2/pak01_dir.vpk',crc:i?'4d724803':'6e4a2442'}));
const root = 'test pack/local';
const values = {source_digest:sourceDigest(material,dependencies),original_albedo:1,roughness:0.685};
const item = {material,dependencies,values};
const bind = 'PBR_PACK material='+material+' root='+root+' digest='+values.source_digest;
const draw = 'DX11_PBR draw='+material+' roughness=0.685 metallic=0.000 normal=0 orm=0 ibl=0 levels=0 scale=1.0 bc5=0 roughness_map=0 kind=world';
const run = (lines,row=item)=>inspect(lines.join('\r\n'),root,[row],()=>assert.fail('Unexpected payload'));
test('Only a draw after this pack and digest counts, with separate IBL states',()=>{
    assert.equal(run([draw]).rows[0].status,'unseen');
    assert.equal(run([bind.replace(root,'other/local'),draw]).selected,0);
    assert.equal(run([draw,bind]).rows[0].status,'bound');
    assert.deepEqual(run([bind,draw,draw.replace('ibl=0','ibl=1')]).rows[0],{material,status:'drawn',ibl:[0,1]});
});
test('Reject stale digests, missing uploads and wrong draw parameters',()=>{
    assert.throws(()=>run([bind.replace(values.source_digest,'crc32:00000000')]));
    assert.throws(()=>run([bind],{...item,values:{...values,normal:'a.dds'}}),/Missing upload/);
    for (const [key,value] of [['kind','model'],['roughness','0.695'],['normal','1'],['metallic','NaN'],['ibl','2']])
        assert.throws(()=>run([bind,draw.replace(new RegExp(' '+key+'=\\S+'),' '+key+'='+value)]));
});
