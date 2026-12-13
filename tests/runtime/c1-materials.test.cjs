'use strict';

const test = require('node:test');
const assert = require('node:assert/strict');
const {sourceDigest} = require('../../scripts/import-pbr.cjs');
const {select,resolve,parseVmt,texturePaths,classify,viewRays,hitFace,main,review,options,scopeRows,checkBindings} =
    require('../../scripts/c1-materials.cjs');

test('preview keeps both sleeping bags, shelf and ashtray stock',()=>{
    for (const material of ['models/props_equipment/sleeping_bag1','models/props_equipment/sleeping_bag2',
        'models/props/cs_office/shelves_metal','models/props_urban/ashtray_stand001'])
        assert.equal(select({material},'stage'),null);
});

test('only the known street probe can be removed and the input is preserved',()=>{
    const material='concrete/concrete_floor_02',sha256='a'.repeat(64);
    const dependencies=['vmt','vtf'].map(ext=>({path:'materials/'+material+'.'+ext,source:'stock',crc:'ab123456'}));
    const values={source_digest:sourceDigest(material,dependencies),probe:'maps/c1m2_streets/c2432_5120_489',detail:sha256+'.dds'};
    const row={material,dependencies,values,maps:{detail:{sha256}}};
    assert.deepEqual(select(row,'stage').fields,{detail:'stage/'+values.detail});
    assert.equal(select(row,'stage','fixed').fields.probe,'maps/c1m2_streets/c2432_5120_489');
    assert.throws(()=>select(row,'stage','typo'));
    for (const override of [{probe:'other'},{source_digest:'crc32:00000000'},{detail:'../bad.dds'},{unknown:'a.dds'}])
        assert.throws(()=>select({...row,values:{...values,...override}},'stage'));
    assert.throws(()=>select({...row,material:'other'},'stage'),/Unexpected map-specific/);
    assert.throws(()=>main('../bad'),/Usage/);
    assert.throws(()=>main('ok','--bad'),/Usage/);
});

test('Patch traces map overrides and inherits stock fields without mutating the parent',()=>{
    const entry=(text,source='stock')=>({source,crc:'ab123456',material:parseVmt(Buffer.from(text))});
    const stock=entry('LightmappedGeneric { "$baseTexture" "A\\B" "$envmap" "env_cubemap" }');
    const files=new Map([
        ['materials/base.vmt',stock],
        ['materials/inner.vmt',entry('Patch { include "Materials\\base.vmt" insert { $bumpmap normal } }')],
        ['materials/top.vmt',entry('Patch { include inner replace { $BaseTexture materials/new.vtf $detail absent } }','map')]
    ]);
    const result=resolve('materials/top.vmt',k=>files.get(k));
    assert.equal(result.root,'materials/base.vmt');
    assert.deepEqual(result.chain.map(d=>d.source),['map','stock','stock']);
    assert.deepEqual(texturePaths(result.fields),[
        {key:'$basetexture',path:'materials/new.vtf'},{key:'$bumpmap',path:'materials/normal.vtf'}]);
    assert.equal(stock.material.fields.$basetexture,'a/b');
    files.set('materials/base.vmt',entry('Patch { include top }'));
    assert.throws(()=>resolve('materials/top.vmt',k=>files.get(k)),/Cyclic Patch/);
    assert.equal(resolve('missing',()=>null).complex,true);
    assert.equal(parseVmt(Buffer.from('LightmappedGeneric { a 1 a 2 }')).complex,true);
});

test('world classification distinguishes pack, unsupported channels and unused variants',()=>{
    const row={world:true,faces:2,fields:{},chain:[{}],inputs:[]};
    assert.equal(classify(row),'needs_art_review');
    assert.equal(classify({...row,faces:0}),'no_world_faces');
    assert.equal(classify({...row,world:false}),'outside_world_scope');
    assert.equal(classify({...row,complex:true}),'review_source');
    assert.equal(classify({...row,fields:{$ssbump:'1'}}),'ssbump');
    assert.equal(classify({...row,chain:[{},{}]}),'map_patch');
    assert.equal(classify(row,{match:false}),'digest_mismatch');
    assert.equal(classify(row,{match:true}),'pack_candidate');
});

test('camera rays keep the nearest front face inside the polygon',()=>{
    const view=viewRays([0,0,0,0,0,0]);
    assert.equal(view.rays.length,153);
    const rectangle=x=>[[x,-2,60],[x,-2,64],[x,2,64],[x,2,60]];
    hitFace(view,[-1,0,0,-20],rectangle(20),'far');
    hitFace(view,[-1,0,0,-10],rectangle(10),'near');
    hitFace(view,[1,0,0,5],rectangle(5),'back');
    hitFace(view,[-1,0,0,-30],rectangle(30),'farther');
    assert.equal(view.rays[76].row,'near');
    assert.equal(view.rays[0].row,undefined);
});

test('review aggregates references per map and keeps camera order',()=>{
    const row={root:'a',world:true,faces:4,area:5,hits:[2,1],inputs:[],reason:'map_patch'};
    const csv=review({roots:[{root:'a'}],scenarios:[{name:'map',poses:[{},{}],refs:[row,row]}]});
    assert.match(csv,/"a","map","2","8","10","4\|2","map_patch"/);
});

test('tile and surface variants are independent and reject ambiguous paths',()=>{
    assert.deepEqual(options([]),{probeMode:'bsp'});
    assert.deepEqual(options(['--fixed']),{probeMode:'fixed'});
    for (const surface of ['soft-v1','soft-v2']) {
        const expected={probeMode:'bsp',tile:'hdr01',surface};
        assert.deepEqual(options(['--tile','hdr01','--surface',surface]),expected);
        assert.deepEqual(options(['--surface',surface,'--tile','hdr01']),expected);
    }
    for (const flags of [['--tile'],['--tile','../hdr01'],['--tile','hdr01','--tile','hdr02'],
        ['--surface','unknown'],['--fixed','--tile','hdr01'],['--tile','--surface']])
        assert.throws(()=>options(flags));
});

test('unrelated BSP patches are excluded without treating them as failed dependencies',()=>{
    const material='maps/c1m3_mall/tile/tile_mall_floor00_3734_-707_8';
    const rows=[{material:'tile/tile_mall_floor00'},{material},{material:'maps/c1m4_atrium/tile/other'}];
    assert.deepEqual(scopeRows(rows,'c1m3_mall'),{eligible:rows.slice(0,2),otherMaps:[rows[2].material]});
    assert.deepEqual(scopeRows(rows,'c1m1_hotel'),{eligible:[rows[0]],otherMaps:[material,rows[2].material]});
    assert.equal(classify({world:true,faces:15,chain:[{},{}]},{match:true}),'pack_patch');
});

test('base preview still requires all 27 draws and 45 distinct uploads',()=>{
    const rows=Array.from({length:27},(_,i)=>({material:'stock/'+i,status:'drawn'}));
    const report={selected:27,uploads:45,rows};
    assert.equal(checkBindings('',rows,report),report);
    assert.throws(()=>checkBindings('',rows,{...report,uploads:46}));
    assert.throws(()=>checkBindings('',rows,{...report,selected:26}));
    rows[0].status='bound';
    assert.throws(()=>checkBindings('',rows,report));
});

test('optional survivor pack is independent of surface and tile selection',()=>{
    const body=['--survivor','bc5-v1'];
    for (const flags of [[],['--surface','soft-v1'],['--tile','hdr01','--surface','soft-v2']])
        assert.deepEqual(options([...body,...flags]),{...options(flags),survivor:'bc5-v1'});
    for (const flags of [['--survivor'],['--survivor','bc5-v2'],['--fixed',...body],[...body,...body]])
        assert.throws(()=>options(flags));
});

test('four bound outfits need three model draws and a normal-mapped skinned base pass',()=>{
    const base=Array.from({length:27},(_,i)=>({material:'stock/'+i,status:'drawn'}));
    const bodies=require('../../scripts/survivor-pbr.cjs').mapping();
    const imported=[...base,...bodies];
    const rows=[...base,...bodies.map(({material},i)=>({material,status:i===3?'bound':'drawn'}))];
    const run=(log,uploads=49)=>checkBindings(log,imported,{selected:31,uploads,rows}).survivors;
    const pass='DX11_PBR skinned='+bodies[0].material+' projector=0 instance_palette=0 normal=1 ibl=0';
    const both=pass+'\r\n'+pass.replace('projector=0','projector=1');
    assert.equal(run(pass).drawn.length,3);
    assert.equal(run(pass).projector,false);
    assert.equal(run(both).projector,true);
    assert.throws(()=>run(pass,48));
    for (const log of ['',pass.replace('normal=1','normal=0'),pass.replace('projector=0','projector=1'),
        pass.replace(bodies[0].material,bodies[3].material),both.replaceAll('ibl=0','ibl=1')])
        assert.throws(()=>run(log));
    for (const i of [0,27,30]) {
        const status=rows[i].status;
        rows[i].status=i===30?'unseen':'bound';
        assert.throws(()=>run(pass));
        rows[i].status=status;
    }
    bodies[2].dependencies[0].crc='00000000';
    assert.throws(()=>run(pass));
});
