'use strict';
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const { indexVpk } = require('./vpk-index.cjs');
const shots = ['empty','dense','marked','clear','removed'];

function inspectPass(log,stdout,stderr,exit,phase) {
    assert.equal(exit.trim(),'0','Unsuccessful exit');
    assert.match(stdout,/ShaderAPI: connected shaderapidx11\.dll/);
    const stopped=stdout.match(/DX11: device stopped, frames ([1-9]\d*), submitted ([1-9]\d*), failed (\d+), distinct failures (\d+), rejected batches (\d+)\./);
    if (stopped) assert.equal(Number(stopped[5]),0,'DX11 rejected batches');
    else assert.match(stdout,/DX11: static uploads \d+ bytes, stream cache hits \d+/,'Missing DX11 shutdown');
    assert.doesNotMatch([log,stdout,stderr].join('\n'),/fatal error|out of memory|unhandled exception|DXGI_ERROR_DEVICE_(?:REMOVED|HUNG|RESET)|AN ERROR HAS OCCURR?ED|column = \(\d+\) : error |DX11: cannot upload texture|^Unknown command: |^PBR_(?:PACK|DDS) |Too many indices|Too many vertices/im);
    const lines=log.split(/\r?\n/).map(x=>x.trim());
    const visits=phase==='cycle' ? ['initial','return'] : ['restart'];
    const expected=visits.flatMap(v=>[...(v==='return'?['Map: c1m1_hotel','DENSITY_HOTEL']:[]),
        'Map: c1m2_streets','DENSITY_BEGIN_'+v,'DENSITY_END_'+v]);
    assert.deepEqual(lines.filter(x=>/^(?:Map: |DENSITY_(?!CARTS))/.test(x)),[...expected,'DENSITY_DONE_'+phase]);
    return visits.map(visit=>{
        const start=lines.indexOf('DENSITY_BEGIN_'+visit), end=lines.indexOf('DENSITY_END_'+visit);
        const block=lines.slice(start+1,end);
        const counts=block.flatMap(x=>x.match(/^DENSITY_CARTS (\d+)$/)?.slice(1).map(Number) ?? []);
        assert.deepEqual(counts,[0,24,24,24,0],visit+' live cart counts');
        const decals=block.flatMap(x=>x.match(/^\d+ decals: \d+ permanent, (\d+) dynamic$/)?.slice(1).map(Number) ?? []);
        assert.deepEqual(decals,[0,0,1,2,3,4,5,6,0],visit+' dynamic decals');
        const details=block.filter(x=>x.startsWith('BSP_DECAL ') && x.includes('material=decals/bloodstain_002 '));
        const positions=new Set();
        for (const line of details) {
            const match=line.match(/entity=0 position=(\d+)\.0,(\d+)\.0,447\.0 .*surface=concrete\/concrete_floor_02 face=\d+ vertices=(\d+) cached=1 alpha=255 batch=1 draw=1 format=([1-9]\d*)/);
            assert(match && +match[3]>=3,visit+' clipped floor decal: '+line);
            positions.add(match[1]+','+match[2]);
        }
        for (const x of [2184,2256,2328]) for (const y of [4796,4868]) assert(positions.has(x+','+y),visit+' missing decal '+x+','+y);
        const poses=block.filter(x=>x.startsWith('setpos ')).map(x=>x.replace(';setang','').split(/\s+/).slice(1).map(Number));
        assert(poses.length===5 && poses.every(p=>p.length===6 && [2280,4696,526,26,100,0].every((v,i)=>Math.abs(v-p[i])<0.1)),visit+' moved camera');
        const images=block.flatMap(x=>x.match(/^Wrote 'screenshots\/density_[a-f0-9]+_(\w+)\.jpg'/)?.slice(1) ?? []);
        assert.deepEqual(images,shots.map(s=>visit+'_'+s),visit+' captures');
        const vram=block.flatMap(x=>x.match(/local VRAM=(\d+) MiB/)?.slice(1).map(Number) ?? []);
        const submissions=[];
        for (const line of block) {
            const match=line.match(/^PERF_SUBMIT frames=(\d+) draws=(\d+) /);
            if (match) submissions.push(Math.round(Number(match[2])/Number(match[1])*100)/100);
        }
        return {visit,processFailures:stopped?Number(stopped[3]):null,counts,decals,positions:positions.size,vramMiB:vram,drawsPerFrame:submissions};
    });
}

function compare(frames,visit) {
    const [empty,dense,marked,clear,removed]=shots.map(name=>{
        const bytes=Buffer.from(frames[visit+'_'+name],'base64');
        assert.equal(bytes.length,320*180*3);
        return bytes;
    });
    function response(before,active,after,xFirst,xLast,yFirst,yLast) {
        let changed=0,recovered=0,residual=0;
        for (let y=yFirst;y<yLast;++y) for (let x=xFirst;x<xLast;++x) {
            const i=(y*320+x)*3;
            const delta=frame=>Math.max(...[0,1,2].map(j=>Math.abs(before[i+j]-frame[i+j])));
            if (delta(active)>=16) {
                changed++;
                if (delta(after)<=8) recovered++;
            }
            if (delta(after)>=16) residual++;
        }
        return {changed,recovered,residual};
    }
    // Exclude the moving team outlines on the right, chat and the lower HUD.
    const models=response(empty,dense,removed,80,247,20,86);
    const marks=response(dense,marked,clear,75,275,58,145);
    assert(models.recovered>=300 && models.recovered>models.residual,visit+' no reversible model coverage '+JSON.stringify(models));
    assert(marks.recovered>=100 && marks.recovered>marks.residual,visit+' no reversible decal coverage '+JSON.stringify(marks));
    // At the fixed pose these six non-overlapping windows cover the individual
    // stain centres. A single large change elsewhere cannot satisfy the gate.
    const centres=[[96,105],[156,112],[226,120],[122,83],[165,86],[212,90]];
    const recoveredPerMark=centres.map(([x,y])=>response(dense,marked,clear,x-9,x+9,y-4,y+4).recovered);
    assert(recoveredPerMark.every(n=>n>=16),visit+' missing visible stain '+recoveredPerMark);
    return {models,marks,recoveredPerMark};
}

function inspect(dir,frames) {
    const root=path.dirname(dir);
    const game=fs.readdirSync(root).filter(name=>name==='Game Root'||name==='游戏 Game Root');
    assert.equal(game.length,1,'Expected one isolated game');
    const key='models/props_urban/shopping_cart001.vvd', index=new Map();
    for (const folder of ['update','left4dead2_dlc3','left4dead2_dlc2','left4dead2_dlc1','left4dead2'])
        indexVpk(path.join(root,game[0],folder,'pak01_dir.vpk'),new Set([key]),index);
    const {data,crc}=index.get(key);
    assert.equal(crc,0x608bf3f6);
    assert.equal(data.toString('ascii',0,4),'IDSV');
    const vertices=data.readUInt32LE(16);
    assert.equal(vertices,2858);
    const passes=['cycle','restart'].map(phase=>{
        const read=name=>fs.readFileSync(path.join(dir,phase,name),'utf8');
        const results=inspectPass(read('console.log'),read('game.log'),read('game.err'),read('exit.txt'),phase);
        const hashes=read('hashes.csv').match(/[a-f0-9]{64}/ig);
        assert.equal(hashes?.length,2,'Missing build and script hashes');
        return {phase,pid:Number(read('pid.txt')),hashes,visits:results.map(r=>({...r,...compare(frames,r.visit)}))};
    });
    assert.deepEqual(passes[0].hashes,passes[1].hashes,'Changed ZIP or fixture');
    assert(passes.every(p=>p.pid>0) && passes[0].pid!==passes[1].pid,'Missing client restart');
    return {verticesPerInstance:vertices,nominalVertices:24*vertices,passes};
}
if (require.main===module) console.log(JSON.stringify(inspect(process.argv[2],JSON.parse(fs.readFileSync(0,'utf8'))),null,2));
module.exports={inspectPass,compare};
