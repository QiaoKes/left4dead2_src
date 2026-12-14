'use strict';
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const {createHash} = require('node:crypto');
const sha = data => createHash('sha256').update(data).digest('hex');
const effects = ['gtao','ssgi','ssr','ibl','shadow'];
const cameras = {c1m2_streets:[2300,4890,506], c3m2_swamp:[-8192,7104,102]};
const size='1280x720';
const debugEffects={11:'gtao',12:'ssgi',13:'ssr'};

function plan(id,quality,noGrain=true,pairedDebug=true) {
    pairedDebug=quality===3 && noGrain && pairedDebug;
    assert(/^lr_[a-f0-9]{10}$/.test(id) && [0,3].includes(quality),'Invalid capture ID or quality');
    const template=fs.readFileSync(path.join(__dirname,'../tests/runtime/lighting_sources.txt'),'utf8')
        .replaceAll('\r','').split('mat_force_tonemap_scale 0')[0];
    const route=Object.keys(cameras);
    const frames=['base','point',...quality ? effects.flatMap(e=>['no_'+e,'restore_'+e]) : [],
        'off','toggle','slide','turn','cut','return'];
    if (quality && noGrain) {
        frames.push('flash_on','flash_no_shadow','flash_restore_shadow');
        for (const view of Object.keys(debugEffects)) {
            frames.push('debug_'+view);
            if (pairedDebug) frames.push('debug_'+view+'_off','debug_'+view+'_restore');
        }
    }
    const script=[];
    for (const map of route) {
        let scene=template;
        if (map==='c3m2_swamp') scene=scene.slice(scene.indexOf('map c1m2_streets coop'))
            .replace('map c1m2_streets coop','changelevel '+map).replace('FinishedMapLoad once','FinishedMapLoad')
            .replaceAll('2300 4890 444','-8192 7104 40').replace('2300,4770,448','-8192,6984,44')
            .replace('2300,4840,502','-8192,7054,98');
        const shot=f=>'echo LR_FRAME_'+f+'\ngetpos\njpeg '+id+'_'+map+'_'+f+' 100';
        const position=scene.match(/^setpos_exact .+$/m)[0];
        const hot=[];
        if (quality) for (const effect of effects) {
            for (const state of [0,1]) {
                const name=(state?'restore_':'no_')+effect;
                hot.push('Test_Wait 0.3','echo LR_SWITCH_'+name,'dx11_test_'+effect+' '+state,'Test_Wait 0.8',shot(name));
            }
        }
        script.push(scene.replace('director_stop','echo LR_BEGIN_'+map+'\ndirector_stop')
            .replace('mat_force_tonemap_scale 1','mat_grain_scale_override 0\nmat_force_tonemap_scale 1\nmat_force_tonemap_scale')
            .replace('jpeg light_before 100',(quality?'echo LR_SWITCH_base\ndx11_test_reset_history\nTest_Wait 0.8\n':'')+shot('base'))
            .replace('jpeg light_point 100',[shot('point'),...hot].join('\n'))
            .replace('jpeg light_off 100',shot('off')).replace('jpeg light_toggle 100',shot('toggle')).trimEnd(),
            '+moveright','Test_Wait 0.18','-moveright',shot('slide'),'Test_RunFrame',
            '+right','Test_Wait 0.32','-right',shot('turn'),'Test_Wait 0.3',
            position,'setang_exact 6 90 0','Test_Wait 0.15',shot('cut'),'Test_Wait 0.3',
            position,'setang_exact 6 -90 0','Test_Wait 0.5',shot('return'),'Test_Wait 0.5');
        if (quality && noGrain) {
            // EF_DIMLIGHT is the player flashlight (public/const.h). Preserve other flags.
            script.push('script ::lrHost <- GetListenServerHost()',
                'script ::lrLight <- NetProps.GetPropInt(lrHost,"m_fEffects") & 4',
                'script NetProps.SetPropInt(lrHost,"m_fEffects",NetProps.GetPropInt(lrHost,"m_fEffects") | 4)',
                'Test_Wait 1');
            for (const f of ['flash_on','flash_no_shadow','flash_restore_shadow']) {
                if (f!=='flash_on') script.push('echo LR_SWITCH_'+f,
                    'dx11_test_shadow '+Number(f==='flash_restore_shadow'),'Test_Wait 0.8');
                script.push('script printl("LR_LIT "+(NetProps.GetPropInt(lrHost,"m_fEffects") & 4))',
                    shot(f),'Test_Wait 0.3');
            }
            // changelevel carries the host's flashlight state into the next map.
            const restoreLight=['script NetProps.SetPropInt(lrHost,"m_fEffects",(NetProps.GetPropInt(lrHost,"m_fEffects") & -5) | lrLight)',
                'Test_Wait 0.3'];
            // light_dynamic uses flags 0 when enabled, 3 when both illumination targets are disabled.
            if (pairedDebug) script.push('ent_fire point_source TurnOn','Test_Wait 1');
            else script.push(...restoreLight);
            for (const [view,effect] of Object.entries(debugEffects)) {
                const f='debug_'+view;
                for (const suffix of pairedDebug?['','_off','_restore']:['']) {
                    const command=suffix?'dx11_test_'+effect+' '+Number(suffix==='_restore'):'dx11_test_view '+view;
                    script.push('echo LR_SWITCH_'+f+suffix,command,'Test_Wait 0.8');
                    if (pairedDebug) script.push('script printl("LR_LIGHTS "+NetProps.GetPropInt(point,"m_Flags")+" "+(NetProps.GetPropInt(lrHost,"m_fEffects") & 4))');
                    script.push(shot(f+suffix),'Test_Wait 0.3');
                }
            }
            script.push('echo LR_SWITCH_debug_0','dx11_test_view 0','Test_Wait 0.8');
            if (pairedDebug) script.push('ent_fire point_source TurnOff',...restoreLight,
                'script printl("LR_RESTORED "+NetProps.GetPropInt(point,"m_Flags")+" "+((NetProps.GetPropInt(lrHost,"m_fEffects") & 4)==lrLight))');
        }
        script.push('echo LR_END_'+map);
    }
    script.push('mat_force_tonemap_scale 0','echo LR_DONE','disconnect','Test_Wait 1','quit');
    return {id,quality,noGrain,pairedDebug,route,frames,scenario:script.join('\n')};
}

function verifyLog(log,{id,quality,noGrain,pairedDebug,route,frames}) {
    const lines=log.split(/\r?\n/).map(s=>s.trimEnd());
    const events=lines.filter(s=>/^(Map: |LR_|setpos |RECEIVER |POINT_SOURCE |DX11_TEST |"mat_force_tonemap_scale" )/.test(s));
    const pending=new Set(route.flatMap(m=>frames.map(f=>id+'_'+m+'_'+f+'.jpg')));
    for (const line of lines.filter(s=>s.startsWith("Wrote 'screenshots/lr_"))) {
        const match=/^Wrote 'screenshots\/([^']+)':.*?\((\d+x\d+)\)/.exec(line);
        assert(match && match[2]===size && pending.delete(match[1]),'Unexpected capture: '+line);
    }
    assert.equal(pending.size,0,'Missing: '+[...pending].join(', '));
    let i=0;
    const expect=value=>assert.equal(events[i++],value);
    const checkSwitch=f=>{
        expect('LR_SWITCH_'+f);
        const view=f.startsWith('debug_')?Number(f.split('_')[1]):0;
        const disabled=view && f.endsWith('_off')?debugEffects[view]:f.replace(/^(flash_)?no_/,'');
        const values=effects.map(e=>e+'='+Number(disabled!==e && !(disabled==='ibl' && e==='ssr')));
        assert.match(events[i++],new RegExp('^DX11_TEST frame=[0-9]+ '+values.join(' ')+' view='+view+' history=0$'));
    };
    const maps=route.map(name=>{
        expect('Map: '+name);
        expect('LR_BEGIN_'+name);
        assert.match(events[i++],/^"mat_force_tonemap_scale" = "1(?:\.0+)?"(?: |$)/);
        expect('RECEIVER models/survivors/survivor_gambler.mdl');
        const poses={};
        for (const f of frames) {
            if (f==='point') expect('POINT_SOURCE true');
            if (quality && (f==='base'||/^(flash_)?(no_|restore_|debug_)/.test(f))) checkSwitch(f);
            if (f.startsWith('flash_')) expect('LR_LIT 4');
            if (pairedDebug && f.startsWith('debug_')) expect('LR_LIGHTS 0 4');
            expect('LR_FRAME_'+f);
            const line=events[i++];
            assert.match(line,/^setpos [\d.eE+-]+ [\d.eE+-]+ [\d.eE+-]+;setang [\d.eE+-]+ [\d.eE+-]+ [\d.eE+-]+$/);
            poses[f]=line.replace(';setang','').split(' ').slice(1).map(Number);
            assert(poses[f].every(Number.isFinite));
            if (!['slide','turn'].includes(f)) {
                const wanted=[...cameras[name],6,f==='cut'?90:-90,0];
                assert(poses[f].every((v,j)=>Math.abs(v-wanted[j])<=0.01),name+' '+f+' camera drift: '+line);
            }
        }
        const {toggle,slide,turn}=poses;
        assert(Math.hypot(slide[0]-toggle[0],slide[1]-toggle[1])>=8,'Missing slide');
        assert(Math.abs(((turn[4]-slide[4]+540)%360)-180)>=8,'Missing turn');
        if (quality && noGrain) checkSwitch('debug_0');
        if (pairedDebug) expect('LR_RESTORED 3 true');
        expect('LR_END_'+name);
        return {name,poses};
    });
    expect('LR_DONE');
    assert.equal(i,events.length,'Extra evidence');
    return maps;
}
function verify(root,id,quality) {
    const read=file=>fs.readFileSync(path.join(root,file),'utf8').replaceAll('\r','').trimEnd();
    // Round one lacked the isolated flashlight triplet. Accept only an exact legacy script.
    const noGrain=read('args.txt').includes(' -dx11testnograin ');
    const batch=plan(id,quality,noGrain,read('scenario.txt').includes('LR_FRAME_debug_11_off'));
    assert.equal(read('scenario.txt'),batch.scenario);
    assert.equal(read('exit.txt'),'0');
    const empty=path.resolve(root,'empty');
    assert.equal(read('args.txt'),'-game left4dead2 -localbaseline -insecure -windowed -noborder -w 1280 -h 720'+
        ' -novid -nojoy -nomouse -nobreakpad -testscript '+id+'.txt -condebug -perfbackground -dx11stats'+
        (quality?' -dx11test':'')+(noGrain?' -dx11testnograin':'')+' -dx11quality '+quality+' -dx11smaa 0 -pbrpackroot "'+empty+
        '" +gpu_level 3 +gpu_mem_level 2 +mat_bumpmap 1 +mat_specular 1 +r_flashlightdepthtexture 1 +sv_lan 1');
    assert.equal(read('hashes.csv'),read('after.csv'));
    const modules=read('hashes.csv').split('\n').slice(1).map(line=>{
        const row=/^"SHA256","[\da-fA-F]{64}","([^"]+)"$/.exec(line);
        assert(row,'Invalid module hash');
        return path.win32.basename(row[1]);
    });
    assert.deepEqual(modules.sort(),['client.dll','engine.dll','materialsystem.dll','server.dll','shaderapidx11.dll','stdshader_dx9.dll']);
    assert(!fs.lstatSync(empty).isSymbolicLink());
    assert.deepEqual(fs.readdirSync(empty),[]);
    const game=read('game.log'), log=read('console.log');
    assert.equal(/^DX11_TEST_NOGRAIN active\s*$/m.test(log+'\n'+game),noGrain,'Grain setting not applied');
    assert(!/DXGI_ERROR_DEVICE_|device (removed|lost|hung|reset)|DX11(?:[: ]+)Present failed|0x887a000[567]|Unknown command.*dx11_test_|AN ERROR HAS OCCURR?ED|column = \(\d+\) : error |^Host_Error|^Fatal error/im.test([game,log,read('game.err')].join('\n')),'Client error');
    assert.match(game,/^DX11: adapter \d+ .+$/m);
    assert.doesNotMatch(game,/DX11: adapter .*(WARP|Microsoft Basic Render Driver)/i);
    assert.deepEqual(game.match(/^ShaderAPI: connected .+$/gm),['ShaderAPI: connected shaderapidx11.dll']);
    const on=Number(quality>0);
    assert.deepEqual(game.match(/^DX11: quality=.+$/gm),['DX11: quality='+quality+' pbr='+on+' ibl='+on+' gtao='+on+' ssgi='+on+' ssr='+on+' smaa=0']);
    assert(game.includes('DX11: first Present succeeded ('+size+')'));
    assert.doesNotMatch(log,/^DX11_PBR draw=|^PBR_(PACK|DDS) |DX11: cannot upload texture|FAILED to call script think function/m);
    const passes=[...log.matchAll(/^DX11_SCENE frame=\d+ size=(\d+x\d+ mode=\d+) /gm)].map(m=>m[1]);
    assert.deepEqual([...new Set(passes)],quality?[size+' mode=0']:[]);
    assert.match(log,new RegExp('^DX11: sampled flashlight shadow depth \\d+x\\d+, filter [\\d.]+ area='+on+'$','m'));
    const maps=verifyLog(log,batch);
    for (const map of maps) {
        map.frames={}; map.sha256={};
        for (const f of batch.frames) {
            const relative=map.name+'/'+f+'.jpg';
            const data=fs.readFileSync(path.join(root,relative));
            assert(data.length>4 && data.readUInt16BE()===0xffd8 && data.readUInt16BE(data.length-2)===0xffd9,relative);
            map.frames[f]=relative;
            map.sha256[f]=sha(data);
        }
    }
    return {schema:1,quality,noGrain,pairedDebug:batch.pairedDebug,build:sha(fs.readFileSync(path.join(root,'hashes.csv'))),size,maps};
}
module.exports={plan,verifyLog,verify};
if (require.main===module) {
    const [action,id,q,root]=process.argv.slice(2);
    assert(['plan','verify'].includes(action) && /^(0|3)$/.test(q));
    console.log(JSON.stringify(action==='plan'?plan(id,Number(q)):verify(root,id,Number(q)),null,2));
}
