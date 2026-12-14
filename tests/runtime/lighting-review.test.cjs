'use strict';
const {test}=require('node:test');
const assert=require('node:assert/strict');
const {plan,verifyLog}=require('../../scripts/lighting-review.cjs');
const id='lr_123456abcd';
function fixture(q,paired=true) {
    const batch=plan(id,q,true,paired);
    const log=[], screenshots=[];
    for (const map of batch.route) {
        log.push('Map: '+map,'LR_BEGIN_'+map,'"mat_force_tonemap_scale" = "1" ( def. "0" )',
            'RECEIVER models/survivors/survivor_gambler.mdl');
        const street=map==='c1m2_streets';
        for (const f of batch.frames) {
            if (f==='point') log.push('POINT_SOURCE true');
            if (q && (f==='base'||f.includes('_') && f!=='flash_on')) {
                const disabled=({debug_11_off:'gtao',debug_12_off:'ssgi',debug_13_off:'ssr'})[f]??f.replace(/^(flash_)?no_/,'');
                log.push('LR_SWITCH_'+f,'DX11_TEST frame=33 gtao='+(disabled==='gtao'?0:1)+
                    ' ssgi='+(disabled==='ssgi'?0:1)+' ssr='+(['ibl','ssr'].includes(disabled)?0:1)+
                    ' ibl='+(disabled==='ibl'?0:1)+' shadow='+(disabled==='shadow'?0:1)+
                    ' view='+(f.startsWith('debug_')?f.slice(6,8):0)+' history=0');
            }
            if (f.startsWith('flash_')) log.push('LR_LIT 4');
            if (paired && f.startsWith('debug_')) log.push('LR_LIGHTS 0 4');
            const x=(street?2300:-8192)+(['slide','turn'].includes(f)?30:0);
            const yaw=f==='cut'?90:f==='turn'?-145:-90;
            log.push('LR_FRAME_'+f,'setpos '+x+(street?' 4890 506':' 7104 102')+';setang 5.998 '+yaw+' 0');
            screenshots.push("Wrote 'screenshots/"+id+'_'+map+'_'+f+".jpg': 2.76 MB (1280x720)");
        }
        if (q) log.push('LR_SWITCH_debug_0','DX11_TEST frame=99 gtao=1 ssgi=1 ssr=1 ibl=1 shadow=1 view=0 history=0');
        if (q && paired) log.push('LR_RESTORED 3 true');
        log.push('LR_END_'+map);
    }
    return {batch,log:[...log,'LR_DONE',...screenshots.reverse()].join('\r\n')};
}

test('fixed route uses a single changelevel and isolated per-effect pairs',()=>{
    for (const q of [0,3]) {
        const {batch,log}=fixture(q);
        const {scenario,frames}=batch;
        assert.equal(frames.length,q?30:8);
        assert.equal(scenario.match(/^map /gm).length,1);
        assert.equal(scenario.match(/^changelevel c3m2_swamp$/gm).length,1);
        assert.equal(scenario.match(/^mat_force_tonemap_scale 1$/gm).length,2);
        assert.equal(scenario.match(/^jpeg /gm).length,2*frames.length);
        assert.equal((scenario.match(/^dx11_test_/gm)||[]).length,q?46:0);
        const maps=verifyLog(log,batch);
        assert.deepEqual(maps.map(m=>m.name),batch.route);
        for (const m of maps) assert.deepEqual(Object.keys(m.poses),frames);
    }
    assert.throws(()=>plan('lr_123456abcd\nquit',3));
    assert.throws(()=>plan(id,1));
});

test('paired views hold lighting and view fixed while changing only the selected effect',()=>{
    const {batch,log}=fixture(3);
    for (const [view,effect] of [[11,'gtao'],[12,'ssgi'],[13,'ssr']]) {
        const part=batch.scenario.split('echo LR_SWITCH_debug_'+view+'\n')[1].split('jpeg '+id+'_c1m2_streets_debug_'+view+'_restore')[0];
        assert.deepEqual(part.match(/^dx11_test_.+$/gm),['dx11_test_view '+view,'dx11_test_'+effect+' 0','dx11_test_'+effect+' 1']);
        assert.equal(part.match(/^script printl\("LR_LIGHTS/gm).length,3);
        const start=log.indexOf('LR_SWITCH_debug_'+view+'_off');
        assert.throws(()=>verifyLog(log.slice(0,start)+log.slice(start).replace(effect+'=0',effect+'=1'),batch));
    }
    const old=fixture(3,false);
    assert.equal(old.batch.frames.length,24);
    assert.equal(verifyLog(old.log,old.batch).length,2);
    assert.throws(()=>verifyLog(old.log,batch));
});

test('reject wrong hot state, stale history, missing evidence and camera drift',()=>{
    const {batch,log}=fixture(3);
    for (const [before,after] of [
        ['ssr=0 ibl=0','ssr=1 ibl=0'],['history=0','history=1'],['LR_LIT 4','LR_LIT 0'],
        ['view=11','view=0'],['LR_SWITCH_debug_0',''],
        ['LR_LIGHTS 0 4','LR_LIGHTS 3 4'],['LR_LIGHTS 0 4','LR_LIGHTS 0 0'],['LR_RESTORED 3 true','LR_RESTORED 3 false'],
        ['LR_SWITCH_restore_ssr',''],['POINT_SOURCE true','POINT_SOURCE false'],['= "1"','= "0"'],
        ['1280x720','640x480'],['2300 4890','2301 4890'],['2330 4890','2300 4890'],
        ['-145','-90'],[' 90 0',' -90 0'],['LR_DONE',''],['swamp_return.jpg','swamp_cut.jpg'],
    ]) {
        assert.throws(()=>verifyLog(log.replace(before,after),batch),before);
    }
});

test('a current capture needs active grain suppression and unchanged modules',t=>{
    const fs=require('node:fs'), path=require('node:path'), os=require('node:os');
    const {verify}=require('../../scripts/lighting-review.cjs');
    const root=fs.mkdtempSync(path.join(os.tmpdir(),'lr-test-'));
    t.after(()=>fs.rmSync(root,{recursive:true,force:true}));
    const write=(file,data)=>fs.writeFileSync(path.join(root,file),data);
    const {batch,log}=fixture(3);
    fs.mkdirSync(path.join(root,'empty'));
    for (const map of batch.route) {
        fs.mkdirSync(path.join(root,map));
        for (const f of batch.frames) write(map+'/'+f+'.jpg',Buffer.from([255,216,0,255,217]));
    }
    write('scenario.txt',batch.scenario);
    write('exit.txt','0');
    write('args.txt','-game left4dead2 -localbaseline -insecure -windowed -noborder -w 1280 -h 720'+
        ' -novid -nojoy -nomouse -nobreakpad -testscript '+id+'.txt -condebug -perfbackground -dx11stats'+
        ' -dx11test -dx11testnograin -dx11quality 3 -dx11smaa 0 -pbrpackroot "'+path.join(root,'empty')+
        '" +gpu_level 3 +gpu_mem_level 2 +mat_bumpmap 1 +mat_specular 1 +r_flashlightdepthtexture 1 +sv_lan 1');
    const manifest=['"Algorithm","Hash","Path"',...['engine','client','server','shaderapidx11','materialsystem','stdshader_dx9']
        .map(name=>'"SHA256","'+'0'.repeat(64)+'","'+name+'.dll"')].join('\n');
    write('hashes.csv',manifest);
    write('after.csv',manifest);
    write('game.err','');
    write('game.log',['DX11: adapter 0 GPU','ShaderAPI: connected shaderapidx11.dll',
        'DX11: quality=3 pbr=1 ibl=1 gtao=1 ssgi=1 ssr=1 smaa=0','DX11: first Present succeeded (1280x720)'].join('\n'));
    const consoleLog=['DX11_SCENE frame=123 size=1280x720 mode=0 history=0',
        'DX11: sampled flashlight shadow depth 512x512, filter 3.0 area=1',log].join('\n');
    write('console.log',consoleLog);
    assert.throws(()=>verify(root,id,3),/Grain setting/);
    write('console.log','DX11_TEST_NOGRAIN active\n'+consoleLog);
    const report=verify(root,id,3);
    assert.equal(report.noGrain,true);
    assert.equal(report.pairedDebug,true);
    assert.equal(report.maps[1].frames.debug_13,'c3m2_swamp/debug_13.jpg');
    assert.match(report.maps[0].sha256.flash_on,/^[0-9a-f]{64}$/);
    write('after.csv','changed');
    assert.throws(()=>verify(root,id,3));
});
