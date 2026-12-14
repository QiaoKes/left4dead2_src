'use strict';
const {test} = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const {plan,verifyLog,verify,smokePlan,verifySmoke,fixturePlan,verifyFixture,verifyRefresh} = require('../../scripts/campaign-visual.cjs');

const id = 'cv_0123456789';
const route = ['c1m2_streets','c3m2_swamp'];
const batch = plan(id, route);
const size = '1280x720';
const refresh = ['FIXTURE_REFRESH_1 ','Addons: read-only list C:\\fixture\\addonlist.txt, accepted=2 skipped=0',
    'FIXTURE_REFRESH_2 ','Addons: read-only refresh reused=2','FIXTURE_REFRESH_END ',''].join('\r\n');

function sample(batchPlan=batch) {
    const lines = ['DX11_SMAA mode=0 size=1280x720 passes=0','DX11_SCENE frame=17 size=1280x720 mode=0 history=0'];
    for (const map of batchPlan.route) {
        lines.push('Map: '+map,'CAMPAIGN_BEGIN_'+map);
        for (const [i,frame] of batchPlan.frames.entries()) {
            lines.push('setpos '+(i ? 50 : 0)+' 2.5 -5;setang -3 '+(i>=2 ? -120 : 120)+' 0',
                "Wrote 'screenshots/"+id+'_'+map+'_'+frame+".jpg': 2 MB (1280x720) compresssed");
        }
        lines.push('CAMPAIGN_END_'+map);
    }
    lines.push('CAMPAIGN_VISUAL_END');
    return lines.map(s=>s.startsWith('CAMPAIGN') ? s+' ' : s).join('\r\n');
}

test('campaign batch uses a single startup and four named screenshots per map',()=>{
    assert.equal(batch.scenario.match(/^map /gm).length,1);
    assert.equal(batch.scenario.match(/^changelevel /gm).length,1);
    assert.equal(batch.scenario.match(/^jpeg /gm).length,8);
    assert.equal(batch.scenario.match(/^Test_WaitForCheckPoint FinishedMapLoad once$/gm).length,1);
    assert.doesNotMatch(batch.scenario,/sv_cheats|director_stop|noclip|sb_stop|impulse/);
    assert.match(plan(id,['c14m2_lighthouse']).scenario,/^map c14m2_lighthouse coop$/m);
});

test('rejects duplicate, unknown or injected campaign names and unsafe identifiers',()=>{
    for (const invalid of [[],[...route,route[0]],['c1m2_FAKE'],['c9m3_shantytown'],['c14m3_escape'],
        ['c1m2_streets\nquit'],['c1m2_streets;quit'],['../c3m2_swamp']])
        assert.throws(()=>plan(id,invalid));
    assert.throws(()=>plan('../cv_0123456789',route));
});

test('checks every pose and map boundary, reports blocked movement independently',()=>{
    const log=sample();
    const result=verifyLog(log,batch,size);
    assert.deepEqual(result.map(r=>r.map),route);
    assert.equal(result[0].distance,50);
    assert.equal(result[0].yaw,120);
    assert(result[0].motionObserved);
    assert.equal(verifyLog(log.replaceAll('setpos 50','setpos 0'),batch,size)[0].motionObserved,false);
    for (const [from,to] of [['Map: c3m2_swamp','Map: c1m2_streets'],['CAMPAIGN_END_c3m2_swamp',''],
        ['_spawn.jpg','_walk.jpg'],['(1280x720)','(800x600)'],['CAMPAIGN_VISUAL_END',''],
        ['setpos 0','setpos NaN'],[id,'cv_1234567890']]) {
        assert(log.includes(from));
        assert.throws(()=>verifyLog(log.replace(from,to),batch,size));
    }
    for (const extra of ['Map: c1m1_hotel','Unknown command: bad','PBR_PACK material=extra','DX11: cannot upload texture'])
        assert.throws(()=>verifyLog(log+'\n'+extra,batch,size));
});

test('smoke checks only two consecutive loads and a single capture per map',()=>{
    const smoke=smokePlan(id);
    assert.deepEqual(smoke.route,['c1m1_hotel','c1m2_streets']);
    assert.equal(smoke.scenario.match(/^jpeg /gm).length,2);
    assert.equal(smoke.scenario.match(/^changelevel /gm).length,1);
    assert.doesNotMatch(smoke.scenario,/forward|right|sv_cheats|director_stop|noclip/);
    assert.throws(()=>plan(id,route,true));
    const log=sample(smoke);
    const lines=log.split('\r\n');
    const writes=lines.filter(line=>line.startsWith('Wrote '));
    const delayed=lines.filter(line=>!line.startsWith('Wrote ')).concat(writes.reverse()).join('\r\n');
    assert.deepEqual(verifyLog(delayed,smoke,size),verifyLog(log,smoke,size));
    assert.throws(()=>verifyLog(delayed+'\n'+writes[0],smoke,size));
    assert.throws(()=>verifyLog(delayed.replace(writes[0],''),smoke,size));
    assert(verifyLog(log,smoke,size).every(r=>r.captured && !('motionObserved' in r)));
    for (const bad of [log.replace('Map: c1m2_streets','Map: c1m1_hotel'),log.replace('_smoke.jpg','_walk.jpg'),
        log.replace('CAMPAIGN_VISUAL_END',''),log+'\nDX11: device removed reason 0x887a0005'])
        assert.throws(()=>verifyLog(bad,smoke,size));
});

test('read-only fixture refresh must reuse every mount on the second menu request',()=>{
    const batch=fixturePlan(id);
    assert.equal(batch.scenario.match(/^update_addon_paths$/gm).length,2);
    assert(batch.scenario.lastIndexOf('update_addon_paths') < batch.scenario.indexOf('map c1m1_hotel'));
    assert.doesNotMatch(smokePlan(id).scenario,/update_addon_paths/);
    const fixtureLog=refresh+sample(batch);
    assert.equal(verifyRefresh(fixtureLog),2);
    assert.equal(verifyRefresh(fixtureLog.replace(/^Addons: read-only list .*$/m,'Addons: read-only refresh reused=2')),2);
    for (const changed of [fixtureLog.replace('reused=2','reused=1'),fixtureLog.replace('skipped=0','skipped=1'),
        fixtureLog.replaceAll('=2','=0'),fixtureLog.replace('FIXTURE_REFRESH_2','FIXTURE_REFRESH_1'),
        fixtureLog.replace('FIXTURE_REFRESH_END',''),fixtureLog.replace('refresh reused=2','refresh deferred, retained=2'),
        fixtureLog.replace('refresh reused=2','list C:\\fixture\\addonlist.txt, accepted=2 skipped=0'),
        'Map: c1m1_hotel\n'+fixtureLog,refresh+fixtureLog,fixtureLog+'\nAddons: skipped VPK reason=error'])
        assert.throws(()=>verifyRefresh(changed));
});

for (const mode of ['campaign','smoke','fixture']) test(mode+' readback checks preset, isolation, script, exit code and captures',t=>{
    const smoke=mode!=='campaign', fixture=mode==='fixture' ? path.resolve('build','private fixture') : null;
    const batch=fixture ? fixturePlan(id) : smoke ? smokePlan(id) : plan(id,route);
    const maps=batch.route;
    const root=fs.mkdtempSync(path.join(os.tmpdir(),'campaign-visual-'));
    t.after(()=>fs.rmSync(root,{recursive:true,force:true}));
    const write=(file,data)=>fs.writeFileSync(path.join(root,file),data);
    fs.mkdirSync(path.join(root,'empty'));
    const args='-game left4dead2 -localbaseline -insecure -windowed -noborder -w 1280 -h 720 -novid -nojoy -nomouse -nobreakpad -testscript '+id+
        '.txt -condebug -perfbackground -dx11stats -dx11quality 3 -dx11smaa 0 -pbrpackroot "'+path.join(root,'empty')+'" +sv_lan 1';
    write('args.txt',fixture ? args.replace('-localbaseline','-readonlyaddons "'+fixture+'"') : args);
    const modules=['engine','shaderapidx11','materialsystem','client','server','stdshader_dx9'];
    const manifest=['"Algorithm","Hash","Path"',...modules.map(m=>'"SHA256","'+'A'.repeat(64)+'","bin/'+m+'.dll"')].join('\n');
    write('hashes.csv',manifest);
    write('after.csv',manifest);
    const game='Could not load chromehtml library.DX11: adapter 0 AMD GPU (1002:7550), 12000 MiB, driver 1\nDX11: feature level 11_1, swap chain 1280x720, vsync 1\nShaderAPI: connected shaderapidx11.dll\nDX11: quality=3 pbr=1 ibl=1 gtao=1 ssgi=1 ssr=1 smaa=0\nDX11: first Present succeeded (1280x720)';
    write('game.log',game);
    write('console.log',(fixture ? refresh : '')+sample(batch));
    write('game.err','');
    write('scenario.txt',batch.scenario);
    write('exit.txt','0');
    for (const map of maps) {
        fs.mkdirSync(path.join(root,map));
        for (const frame of batch.frames) write(map+'/'+frame+'.jpg',Buffer.from('ffd81122ffd9','hex'));
    }
    const check=()=>fixture ? verifyFixture(root,id,'3',size,fixture) : smoke ? verifySmoke(root,id,'3',size) : verify(root,id,'3',size,route);
    assert.equal(check().results.length,2);
    if (fixture) {
        assert.equal(check().refreshReused,2);
        assert.equal(check().fixture,fixture);
        assert.throws(()=>verifySmoke(root,id,'3',size));
        assert.throws(()=>verifyFixture(root,id,'3',size,fixture+'-other'));
        write('console.log',sample(batch));
        assert.throws(check);
        write('console.log',refresh+sample(batch));
    }
    if (smoke) {
        write('game.log',game.replace('AMD GPU','Microsoft Basic Render Driver'));
        assert.throws(check,/adapter/);
        write('game.log',game);
    }
    for (const [name,data] of [['game.err','DXGI_ERROR_DEVICE_REMOVED'],['game.log',game+'\nDX11 Present failed.'],['game.log',game.replace('dx11.dll','dx9.dll')],['game.log',game.replace('ssgi=1','ssgi=0')],
        ['exit.txt','1'],['args.txt',args+' -dx11smaa 2'],['after.csv',manifest.replace('engine','other')],
        ['scenario.txt',batch.scenario+'\nquit'],['console.log',sample(batch).replace('passes=0','passes=3')],
        [maps[1]+'/'+batch.frames[0]+'.jpg','corrupt']]) {
        const saved=fs.readFileSync(path.join(root,name));
        write(name,data);
        assert.throws(check);
        write(name,saved);
    }
    write('empty/materials.kv','unexpected');
    assert.throws(check);
});

test('quick campaign coverage verifies both endpoints and measures yaw against spawn',()=>{
    const routes=require('../../scripts/campaign-visual.cjs').campaigns();
    assert.equal(routes.length,14);
    assert.equal(new Set(routes.flat()).size,57);
    for (const [i,r] of routes.entries()) {
        assert.ok(r.length && r.every(name=>name.startsWith('c'+(i+1)+'m')));
        const b=plan(id,r,false,false,true);
        assert.deepEqual(b.frames,['spawn','settled']);
        assert.equal(b.scenario.match(/^jpeg /gm).length,2*r.length);
        const log=sample(b).replaceAll('setpos 50 2.5 -5;setang -3 120','setpos 50 2.5 -5;setang -3 -120');
        assert.ok(verifyLog(log,b,size).every(m=>m.motionObserved && m.yaw===120));
        assert.throws(()=>verifyLog(log.replace('_settled.jpg','_walk.jpg'),b,size));
    }
});
