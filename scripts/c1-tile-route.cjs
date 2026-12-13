'use strict';

// Separate two-map camera pass. A draw is session evidence, not a pixel ID.
const fs=require('node:fs');
const path=require('node:path');
const assert=require('node:assert/strict');
const {createHash}=require('node:crypto');
const {inspectMap,stock}=require('./c1-materials.cjs');
const {verifySources,collect}=require('./c1-tile.cjs');
const {inspect}=require('./remix-evidence.cjs');
const {entityLump}=require('./check-c1-sources.cjs');
const route=path.resolve(__dirname,'../tests/runtime/c1_tile_route.txt');
const manifests=new Map([
    ['cbe684087a7e06aed22dcf51876733c605425785237e9c6a51380bc52cecdc30',55],
    ['7e657696c821fab6e72b987b62045a575b9162521f1cebba3b0bce5c1dfa32d7',51],
    ['dd1762fb3338b04720749ab0de528e0f9f729de2f8a92dd82a8a6ca1f51e8d36',55]
]);

// Read only the rectangle and corner elevations. Versions 16/14 have the
// CNavArea and TerrorNavArea layout used by the two stock update NAVs.
function navAreas(b) {
    assert.equal(b.readUInt32LE(0),0xfeedface);
    assert.equal(b.readUInt32LE(4),16);
    assert.equal(b.readUInt32LE(8),14);
    let p=17;
    const u32=()=>{const v=b.readUInt32LE(p);p+=4;return v;};
    const skipList=n=>{const count=u32();p+=count*n;assert(p<=b.length);};
    assert.equal(b.readUInt16LE(p),0,'Unexpected place table');
    p=b.indexOf(0,p+3)+1;
    assert(p>20 && b.readUInt16LE(p)===0,'Unexpected population or fog directory');
    p+=2;
    const count=u32(),areas=[];
    assert(count>0 && count<100000);
    for (let i=0;i<count;i++) {
        const id=u32();
        p+=4; // navigation attributes
        const [x,y,z,X,Y,Z,ne,sw]=Array.from({length:8},(_,j)=>b.readFloatLE(p+4*j));
        assert(x<X && y<Y && Number.isFinite(z+Z+ne+sw));
        areas.push({id,x,y,X,Y,height:(z+Z+ne+sw)/4});
        p+=32;
        for (let d=0;d<4;d++) skipList(4);
        const hiding=b.readUInt8(p++);
        p+=17*hiding;
        const encounters=u32();
        for (let j=0;j<encounters;j++) {
            p+=10;
            const spots=b.readUInt8(p++);
            p+=5*spots;
        }
        p+=2;
        skipList(4);skipList(4); // ladders
        p+=24+6; // occupy times, light, spawn attributes and fog place
        skipList(5); // visible areas
        p+=4;
        assert(p<=b.length);
    }
    return areas;
}

function context(game,shots) {
    return ['c1m3_mall','c1m4_atrium'].map(map=>{
        const base=path.join(game,'update/maps',map);
        const areas=navAreas(fs.readFileSync(base+'.nav'));
        const {entities}=entityLump(fs.readFileSync(base+'_l_0.lmp'),true);
        const mall=map==='c1m3_mall';
        const targets=entities.filter(e=>mall?
            e.classname[0]==='func_button' && e.onpressed?.some(s=>s.startsWith('sound_alarm\x1bFadeOut\x1b')):
            e.classname[0]==='point_prop_use_target' && e.targetname?.[0]==='pour_target');
        assert.equal(targets.length,1);
        const target=targets[0].origin[0].split(' ').map(Number);
        const views=shots.filter(s=>s.map===map).map(({id,pose})=>{
            const [x,y,z]=pose;
            let nearest=Infinity,area;
            for (const a of areas) {
                const d=Math.hypot(Math.max(a.x-x,x-a.X,0),Math.max(a.y-y,y-a.Y,0),a.height-z);
                if (d<nearest) {nearest=d;area=a.id;}
            }
            return {id,pose,area,navDistance:Math.round(nearest*100)/100};
        });
        return {map,areas:areas.length,target,views};
    });
}

function cameras(script) {
    const groups=script.replaceAll('\r','').split(/^(?:map|changelevel) /m).slice(1);
    const maps=groups.map(g=>g.split(/\s/)[0]);
    assert.deepEqual(maps,['c1m3_mall','c1m4_atrium']);
    const shots=groups.flatMap((text,i)=>[...text.matchAll(/^echo TILE_(\w+)\nsetpos_exact (.+)\nsetang_exact (.+)\nTest_Wait 2\ngetpos\njpeg \1 98$/gm)].map(m=>{
        const pose=(m[2]+' '+m[3]).split(/\s+/).map(Number);
        assert(pose.length===6 && pose.every(Number.isFinite) && pose[5]===0);
        return {map:maps[i],id:m[1],pose};
    }));
    assert.equal(new Set(shots.map(r=>r.id)).size,shots.length);
    assert.equal(shots.length,[...script.matchAll(/^jpeg /gm)].length);
    for (const id of ['mall_hall','mall_alarm','atrium_pour']) assert(shots.some(r=>r.id===id));
    return shots;
}

function plan(shots) {
    const vmts=stock(new Set(['materials/tile/tile_mall_floor00.vmt']));
    const targets=[];
    for (const map of ['c1m3_mall','c1m4_atrium']) {
        const views=shots.filter(r=>r.map===map);
        const {refs}=inspectMap(map,vmts,views.map(r=>r.pose));
        for (const r of refs.filter(r=>r.root==='materials/tile/tile_mall_floor00.vmt')) {
            const hits=Object.fromEntries(views.map((v,i)=>[v.id,r.hits[i]]).filter(([,n])=>n));
            targets.push({material:r.file.slice(10,-4),faces:r.faces,hits});
        }
    }
    assert.equal(targets.length,24);
    return targets;
}

function cameraDrift(log,shots) {
    const errors=[];
    const markers=[...log.matchAll(/^Map: (\S+)|^TILE_(\w+)\s*$/gm)];
    const expected=[];
    let map;
    for (const shot of shots) {
        if (shot.map!==map) expected.push(map=shot.map);
        expected.push(shot.id);
    }
    assert.deepEqual(markers.map(m=>m[1]||m[2]),[...expected,'ROUTE_END']);
    for (let i=0;i<markers.length-1;i++) {
        const id=markers[i][2];
        if (!id) continue;
        const block=log.slice(markers[i].index,markers[i+1].index);
        const m=/^setpos ([-.0-9 ]+);setang ([-.0-9 ]+)$/m.exec(block);
        assert(m,'Missing getpos '+id);
        const actual=(m[1]+' '+m[2]).trim().split(/\s+/).map(Number);
        const pose=shots.find(s=>s.id===id).pose.slice();
        pose[2]+=62;
        assert.equal(actual.length,6);
        for (let k=0;k<6;k++) {
            const diff=actual[k]-pose[k];
            if (!(Math.abs(k<3?diff:diff-360*Math.round(diff/360))<0.05)) errors.push({id,axis:k,diff});
        }
    }
    return errors;
}

function positions(log,shots) {
    const errors=cameraDrift(log,shots);
    assert(!errors.length,'Camera drift '+JSON.stringify(errors));
}

function recorded(file) {
    const dir=path.dirname(path.resolve(file));
    const id=path.basename(dir);
    assert(/^tile_[0-9a-f]{10}$/.test(id),'Expected an archived tile run');
    // The driver prefixes screenshot names only. Replaying a previous run
    // must use its own positions even if the checked-in cameras change.
    return fs.readFileSync(path.join(dir,'scenario.txt'),'utf8').replaceAll('jpeg '+id+'_','jpeg ');
}

function tileDraws(root,log,targets) {
    const read=name=>fs.readFileSync(path.join(root,name));
    const manifest=createHash('sha256').update(read('materials.kv')).digest('hex');
    assert(manifests.has(manifest),'Unexpected tile preview manifest');
    const {imported,skipped}=JSON.parse(read('report.json'));
    assert.deepEqual(skipped,[]);
    assert.equal(imported.length,manifests.get(manifest));
    const tiles=imported.filter(r=>r.material.startsWith('maps/'));
    const deps=rows=>rows.map(({material,dependencies})=>({material,dependencies}));
    assert.deepEqual(deps(tiles),deps(collect().materials));
    const report=inspect(log,root,imported,read);
    const verified=verifySources(log,tiles,report.rows);
    const rows=targets.map(t=>{
        const row=report.rows.find(r=>r.material===t.material);
        return {...t,status:row.status,ibl:row.ibl};
    });
    const boundOnly=rows.filter(r=>r.status!=='drawn').map(r=>r.material);
    return {verified,drawn:rows.length-boundOnly.length,boundOnly,rows};
}

function evidence(root,log,shots,targets) {
    positions(log,shots);
    return {...tileDraws(root,log,targets),cameras:shots.length};
}

function stockEvidence(log,shots) {
    positions(log,shots);
    assert.doesNotMatch(log,/^(?:PBR_(?:PACK|DDS)|DX11_PBR draw=)/m,'Unexpected stock enhancement');
    assert.match(log,/^VPK_SOURCE file=materials\\tile\\tile_mall_floor00\.vtf winner=".*\\left4dead2\\pak01_dir\.vpk"$/im);
    return {variant:'stock',verified:0,drawn:0,boundOnly:[],rows:[],cameras:shots.length};
}

if (require.main===module) {
    const [root,file]=process.argv.slice(2);
    const shots=cameras(root==='--plan'?fs.readFileSync(route,'utf8'):recorded(file));
    if (root==='--stock') console.log(JSON.stringify(stockEvidence(fs.readFileSync(file,'utf8'),shots),null,2));
    else if (root==='--plan') console.log(JSON.stringify({shots,targets:plan(shots),
        context:context(path.resolve(__dirname,'../build/windows/x64/release/game'),shots)},null,2));
    else {
        const result=evidence(fs.realpathSync(root),fs.readFileSync(file,'utf8'),shots,plan(shots));
        result.context=context(path.resolve(root,'../../..'),shots);
        console.log(JSON.stringify(result,null,2));
        if (result.boundOnly.length) process.exitCode=1;
    }
}
module.exports={cameras,positions,plan,evidence,navAreas,context,recorded,cameraDrift,tileDraws,stockEvidence};
