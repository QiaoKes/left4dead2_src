'use strict';
const test=require('node:test');
const assert=require('node:assert/strict');
const fs=require('node:fs');
const path=require('node:path');
const {cameras,positions,cameraDrift,navAreas}=require('../../scripts/c1-tile-route.cjs');
const script=fs.readFileSync(path.join(__dirname,'c1_tile_route.txt'),'utf8').replaceAll('\r','');
const shots=cameras(script);

test('update NAV 16/14 reads four corner heights and checks area boundaries',()=>{
    const b=Buffer.alloc(27+109);
    b.writeUInt32LE(0xfeedface,0);
    b.writeUInt32LE(16,4);
    b.writeUInt32LE(14,8);
    b.writeUInt32LE(1,23);
    b.writeUInt32LE(47,27);
    [0,0,10,25,50,12,14,16].forEach((n,i)=>b.writeFloatLE(n,35+4*i));
    assert.deepEqual(navAreas(b),[{id:47,x:0,y:0,X:25,Y:50,height:13}]);
    assert.throws(()=>navAreas(b.subarray(0,-1)));
    for (const offset of [0,4,8,17,21,23,75]) {
        const bad=Buffer.from(b);
        bad[offset]++;
        assert.throws(()=>navAreas(bad));
    }
});

function transcript() {
    const lines=[];
    let map;
    for (const shot of shots) {
        if (map!==shot.map) lines.push('Map: '+(map=shot.map));
        const [x,y,z,p,a]=shot.pose;
        lines.push('TILE_'+shot.id+' ','setpos '+[x,y,z+62].join(' ')+';setang '+[p,a-360,0].join(' '));
    }
    return [...lines,'TILE_ROUTE_END '].join('\r\n');
}

test('route is a separate two-map camera script with distinct shots',()=>{
    assert.deepEqual(['c1m3_mall','c1m4_atrium'].map(map=>shots.filter(s=>s.map===map).length),[7,13]);
    assert.deepEqual(cameras(script.replaceAll('\n','\r\n')),shots);
    assert.throws(()=>cameras(script.replace('jpeg mall_hall','jpeg mall_lower')));
    assert.throws(()=>cameras(script.replaceAll('mall_lower','mall_corner')));
    assert.throws(()=>cameras(script.replace('map c1m3_mall','map c1m1_hotel')));
});

test('route verifies eye height, angle wrapping, marker order and complete map sequence',()=>{
    const log=transcript();
    positions(log,shots);
    for (const changed of [
        log.replace('TILE_ROUTE_END',''),log.replace('TILE_mall_hall','TILE_mall_upper'),
        log.replace('2464 -160 98','2464 -160 36'),log.replace('9 -450 0','10 -450 0'),
        log.replace('Map: c1m4_atrium','Map: c1m3_mall'),log.replace('setpos','invalid')
    ]) assert.throws(()=>positions(changed,shots));
});

test('route reports all collision offsets and still rejects the full run',()=>{
    const log=transcript().replace('-4012 -3005 602','-4012 -3005 598.03125')
        .replace('-3700 -3430 346','-3700 -3418 342.03125');
    assert.deepEqual(cameraDrift(log,shots),[
        {id:'atrium_lift',axis:2,diff:-3.96875},
        {id:'atrium_middle_east',axis:1,diff:12},
        {id:'atrium_middle_east',axis:2,diff:-3.96875}
    ]);
    assert.throws(()=>positions(log,shots),/Camera drift/);
});

const {stockEvidence}=require('../../scripts/c1-tile-route.cjs');
const {validatePair,validateRun,page}=require('../../scripts/compare-c1-tile-route.cjs');
const source=String.raw`VPK_SOURCE file=materials\tile\tile_mall_floor00.vtf winner="E:\fixture\left4dead2\pak01_dir.vpk"`;
const aa='DX11_SMAA mode=2 size=1280x720 passes=3';
const quality='DX11: quality=3 pbr=1 ibl=1 gtao=1 ssgi=1 ssr=1 smaa=2';
const key='tile_0123456789';
const log=[transcript(),source,aa,...shots.map(s=>"Wrote 'screenshots/"+key+'_'+s.id+".jpg': 2.76 MB (1280x720)")].join('\r\n');

test('stock route requires original VPK, clean material logs and settled cameras',()=>{
    assert.equal(stockEvidence(log,shots).drawn,0);
    for (const bad of [log.replace(source,''),log.replace('pak01_dir','addon_dir'),log.replace('2464 -160 98','2464 -160 97'),
        ...['PBR_PACK material=x','PBR_DDS file=x','DX11_PBR draw=x'].map(v=>log+'\n'+v)])
        assert.throws(()=>stockEvidence(bad,shots));
});

test('route pairing requires same runtime settings and ordered 720p outputs',()=>{
    assert.equal(validateRun(log,quality,key,shots).length,20);
    for (const bad of [log.replace(aa,''),log+'\n'+aa.replace('passes=3','passes=0'),log.replace('1280x720)','1920x1080)'),
        log.replace(key+'_mall_hall',key+'_mall_corner'),log.replace('Wrote','failed'),log+'\nsetpos 0 0 0;setang 0 0 0'])
        assert.throws(()=>validateRun(bad,quality,key,shots));
    assert.throws(()=>validateRun(log,quality.replace('smaa=2','smaa=1'),key,shots));
});

test('paired camera tolerances, launch flags and all 24 distinct tile draws are required',()=>{
    const a={poses:validateRun(log,quality,key,shots),scenario:script,command:'same'};
    const b=structuredClone(a);
    b.poses[0][4]+=360;
    const report={verified:24,drawn:24,rows:Array.from({length:24},(_,i)=>({material:'m'+i,status:'drawn',ibl:[1]}))};
    validatePair(a,b,report);
    for (const delta of [{command:'changed'},{scenario:script+'quit'},{poses:b.poses.slice(1)}])
        assert.throws(()=>validatePair(a,{...b,...delta},report));
    for (const edit of [r=>r.verified--,r=>r.drawn--,r=>r.rows[0].ibl=[0],r=>r.rows[0].status='bound',
                        r=>r.rows[0].material='m2']) {
        const invalid=structuredClone(report);
        edit(invalid);
        assert.throws(()=>validatePair(a,b,invalid));
    }
    b.poses[1][0]+=.02;
    assert.throws(()=>validatePair(a,b,report),/Different camera/);
});

test('tile page exposes all views with separate blocked and ordinary groups',()=>{
    const html=page({normal:['mall_hall'],narrow:['mall_corner'],other:shots.slice(2).map(s=>s.id),
        enhanced:key,stock:'tile_abcdef0123',zip:'0'.repeat(64),views:[]});
    assert.equal([...html.matchAll(/<option>/g)].length,20);
    for (const id of ['mall_hall','atrium_pour','atrium_storefront']) assert(html.includes('<option>'+id+'</option>'));
    assert.match(html,/窄面与遮挡/);
    assert.match(html,/普通地砖/);
    new Function(/<script>([\s\S]+)<\/script>/.exec(html)[1]);
});

test('route archives reject replaced ZIP and altered camera script bytes',t=>{
    const os=require('node:os'),{createHash}=require('node:crypto');
    const {archive}=require('../../scripts/c1-preview-audit.cjs');
    const base=fs.mkdtempSync(path.join(os.tmpdir(),'tile-route-'));
    t.after(()=>fs.rmSync(base,{recursive:true,force:true}));
    const dir=path.join(base,key);
    fs.mkdirSync(dir);
    const zip=path.join(base,'runtime.zip'),scenario=path.join(dir,'scenario.txt');
    fs.writeFileSync(zip,'test runtime');
    fs.writeFileSync(scenario,'jpeg '+key+'_mall_hall 98\n');
    const rows=[zip,scenario].map(f=>'"SHA256","'+createHash('sha256').update(fs.readFileSync(f)).digest('hex')+'","'+f+'"');
    const files={'hashes.csv':['header',...rows].join('\n'),'exit.txt':'0','console.log':log,'game.err':'',
        'game.log':'ShaderAPI: connected shaderapidx11.dll\nDX11: static uploads 1 bytes, stream cache hits 1',
        'mall_hall.jpg':'placeholder'};
    for (const [file,value] of Object.entries(files)) fs.writeFileSync(path.join(dir,file),value);
    assert.equal(archive(dir,[zip]).count,1);
    for (const file of [zip,scenario]) {
        const saved=fs.readFileSync(file);
        fs.appendFileSync(file,'x');
        assert.throws(()=>archive(dir,[zip]),/Changed archive/);
        fs.writeFileSync(file,saved);
    }
});
