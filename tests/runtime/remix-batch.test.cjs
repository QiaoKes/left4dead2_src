'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const {dependencies,parseLooks,channels,deferred,prepare} = require('../../scripts/remix-batch.cjs');
const approved = require('../../scripts/remix-reviewed.json');
const review = approved.find(r=>r.extra.length);
const {hash,material} = review;
const vmt = 'materials/'+material+'.vmt', vtf = 'materials/'+material+'.vtf';
const match = {hash,method:'xxh3_64',mip:0,vtf,crc:review.vtf,baseReferences:[vmt],otherReferences:[]};
const source = 'left4dead2/pak01_007.vpk';
const entries = new Map([[vmt,{source,crc:parseInt(review.vmt,16)}],[vtf,{source,crc:parseInt(review.vtf,16)}],
    ...review.extra.map(e=>[e.path,{source,crc:parseInt(e.crc,16)}])]);

test('Stock overrides pin unique reviewed mip 0 identities and all extra dependencies in order',()=>{
    assert.equal(approved.length,22);
    for (const key of ['hash','material']) assert.equal(new Set(approved.map(r=>r[key])).size,approved.length);
    const deps = dependencies(review,match,entries);
    assert.deepEqual(deps.map(r=>r.path),[vmt,vtf,...review.extra.map(e=>e.path)]);
    assert(deps.every(r=>r.source==='left4dead2/pak01_dir.vpk'));
    for (const change of [{mip:1},{method:'fnv'},{baseReferences:[vmt,'other']},{otherReferences:['overlay']}])
        assert.throws(()=>dependencies(review,{...match,...change},entries));
    for (const [file,data] of entries) {
        for (const change of [{source:'update/pak01_007.vpk'},{source:'left4dead2/mod.vpk'},{crc:0}])
            assert.throws(()=>dependencies(review,match,new Map(entries).set(file,{...data,...change})));
    }
});
test('Only global Looks can authorize assignments in hq_props',()=>{
    const text = ['#usda 1.0','over "RootNode"','{','over "Looks"','{','over "mat_A"','{','over "Shader"',
        '{','}','}','}','    over "meshes"','{','over "mat_B"','{','}','}','}'].join('\n');
    assert.deepEqual([...parseLooks('hq_props.usda',text).keys()],['mat_A']);
    assert.throws(()=>parseLooks('hq_world.usda',text));
    assert.throws(()=>parseLooks('hq_props.usda',text+text));
});
test('Only backed lower constants survive composition and other shader features fail closed',()=>{
    const entry = {fields:{albedo:'./assets/a.dds',roughness:'./assets/r.dds'},issues:[]};
    const row = {prim:'RootNode/Looks/mat_'+hash+'/Shader',layer:'comp_world.usda',field:'metallic_constant',value:'0'};
    const metal = 'unsupported: asset inputs:metallic_texture = @./assets/m.dds@ (';
    const full = {...entry,issues:[metal]};
    assert.deepEqual(channels(hash,full,[row]),{fields:{albedo:'assets/a.dds',roughness:'assets/r.dds'},
        metal:'assets/m.dds',fallback:{metallic_constant:'0'}});
    assert.throws(()=>channels(hash,entry,[row]));
    for (const change of [{layer:'z_temp.usda'},{field:'emissive'},{value:'1.1'},{prim:'RootNode/meshes'}])
        assert.throws(()=>channels(hash,full,[{...row,...change}]));
    assert.throws(()=>channels(hash,full,[row,row]));
    for (const issue of [metal,'unsupported: float inputs:displace_in = 1','unsupported: asset inputs:height_texture = @@'])
        assert.throws(()=>channels('0000000000000001',{...entry,issues:[metal,issue]},[]));
});
test('Keep effects, animated water, shared materials and mesh overrides out of the pack',()=>{
    assert.equal(deferred(['comp_water.usda'],[],{vmt}),'animated_water');
    assert.equal(deferred(['comp_water.usda'],[],match),'flow_map');
    assert.equal(deferred(['comp_effects.usda'],[],match),'effect_alpha');
    assert.equal(deferred([],[{prim:'RootNode/meshes/foo'}],match),'mesh_local');
    assert.equal(deferred([],[],{baseReferences:['a','b']}),'shared_base');
    for(const run of ['../test','X:/test','']) assert.throws(()=>prepare(run,'python'),/Usage/);
    assert.throws(()=>prepare('missing-codec'),/Usage/);
});
test('Stock albedo overlays are disjoint from replacement targets and reject added inputs',()=>{
    const {stockChannels} = require('../../scripts/remix-batch.cjs');
    const candidates = require('../../scripts/remix-stock.json');
    assert.equal(candidates.length,8);
    const all = [...candidates,...approved];
    for (const key of ['hash','material']) assert.equal(new Set(all.map(r=>r[key])).size,all.length);
    const entry={fields:{fallback:0,metallic:0.55},issues:[]};
    assert.deepEqual(stockChannels(candidates[0].hash,entry),{roughness:0,metallic:0.55});
    for (const change of [{albedo:'a.dds'},{normal:'n.dds'},{metallic:2},{fallback:'0'}])
        assert.throws(()=>stockChannels(candidates[0].hash,{...entry,fields:{...entry.fields,...change}}));
    const carpet='74A8BBCD43CF5A86';
    const fields={normal:'./assets/n.dds',roughness:'./assets/r.dds'};
    assert.deepEqual(stockChannels(carpet,{fields,issues:[]}),{normal:'assets/n.dds',roughness:'assets/r.dds'});
    assert.throws(()=>stockChannels(carpet,entry));
    assert.throws(()=>stockChannels(carpet,{fields,issues:['unsupported metadata']}));
});
test('Each shared DDS reference records its own pack, deferred reason or ORM component',()=>{
    const {traceReference} = require('../../scripts/remix-batch.cjs');
    const ref={hash,layer:'hq_world.usda',line:42,prim:'Looks/X',field:'reflectionroughness_texture',target:'r.dds'};
    const row={hash,material,authored:[ref],status:'stock_overlay',fields:{roughness:'r.dds'},values:{roughness:'mapped.dds'}};
    const overlay=traceReference(ref,[row],[]);
    assert.equal(overlay.pack,'stock/local');
    assert.equal(overlay.output,'mapped.dds');
    assert.equal(traceReference(ref,[{...row,status:'deferred',reason:'glass'}],[]).reason,'glass');
    assert.equal(traceReference({...ref,hash:''},[],[]).reason,'named_node');
    const tasks=[{hash,metal:'m.dds',roughness:'r.dds'}];
    const packed={...row,status:'imported',fields:{},values:{orm:'orm.dds'}};
    assert.equal(traceReference(ref,[packed],tasks).component,'G');
    const metal={...ref,field:'metallic_texture',target:'m.dds'};
    assert.equal(traceReference(metal,[{...packed,authored:[metal]}],tasks).component,'B');
    for (const change of [{line:41},{target:'m.dds'},{hash:'unknown'},{prim:'Other'}])
        assert.throws(()=>traceReference({...ref,...change},[packed],tasks));
});
