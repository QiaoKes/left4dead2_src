'use strict';
// Build a single-process route, then independently read back the capture log.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');

const maps = new Set([
    'c1m1_hotel','c1m2_streets','c1m3_mall','c1m4_atrium',
    'c2m1_highway','c2m2_fairgrounds','c2m3_coaster','c2m4_barns','c2m5_concert',
    'c3m1_plankcountry','c3m2_swamp','c3m3_shantytown','c3m4_plantation',
    'c4m1_milltown_a','c4m2_sugarmill_a','c4m3_sugarmill_b','c4m4_milltown_b','c4m5_milltown_escape',
    'c5m1_waterfront','c5m2_park','c5m3_cemetery','c5m4_quarter','c5m5_bridge',
    'c6m1_riverbank','c6m2_bedlam','c6m3_port','c7m1_docks','c7m2_barge','c7m3_port',
    'c8m1_apartment','c8m2_subway','c8m3_sewers','c8m4_interior','c8m5_rooftop',
    'c9m1_alleys','c9m2_lots',
    'c10m1_caves','c10m2_drainage','c10m3_ranchhouse','c10m4_mainstreet','c10m5_houseboat',
    'c11m1_greenhouse','c11m2_offices','c11m3_garage','c11m4_terminal','c11m5_runway',
    'c12m1_hilltop','c12m2_traintunnel','c12m3_bridge','c12m4_barn','c12m5_cornfield',
    'c13m1_alpinecreek','c13m2_southpinestream','c13m3_memorialbridge','c13m4_cutthroatcreek',
    'c14m1_junkyard','c14m2_lighthouse'
]);
const frames = ['spawn','walk','turn','settled'];
const smokeRoute = ['c1m1_hotel','c1m2_streets'];
function campaigns() {
    return Array.from({length:14}, (_,i)=>[...maps].filter(m=>m.startsWith('c'+(i+1)+'m')));
}
function plan(id, route, smoke=false, fixture=false, quick=false, addon=false) {
    assert(!quick || (!smoke && !fixture), 'Incompatible capture modes');
    assert(/^cv_[a-f0-9]{10}$/.test(id), 'Invalid test ID');
    assert(route.length && new Set(route).size === route.length, 'Empty or duplicate maps');
    if (addon) assert(fixture && smoke, 'Addon maps need an isolated fixture');
    else if (smoke) assert.deepEqual(route,smokeRoute,'Invalid smoke route');
    const script = ['Test_Wait 6','Test_SendKey \\r','Test_Wait 2'];
    if (fixture) {
        assert(smoke, 'Fixture runs require the two-map smoke route');
        // The engine intentionally ignores update_addon_paths while connected.
        script.push('echo FIXTURE_REFRESH_1','update_addon_paths','Test_RunFrame',
            'echo FIXTURE_REFRESH_2','update_addon_paths','Test_RunFrame','echo FIXTURE_REFRESH_END');
    }
    route.forEach((map,i) => {
        if (addon) assert(/^[a-z0-9][a-z0-9_-]{0,47}$/.test(map) && !maps.has(map), 'Invalid addon map: '+map);
        else assert(maps.has(map), 'Unknown campaign map: '+map);
        script.push(i ? 'changelevel '+map : 'map '+map+' coop',
            'Test_WaitForCheckPoint FinishedMapLoad'+(i ? '' : ' once'),
            'Test_Wait 4','unpause','Test_Wait '+(smoke ? 1 : map.includes('m1_') ? 19 : quick ? 2 : 6),
            'echo CAMPAIGN_BEGIN_'+map);
        const shot = name => script.push('getpos','jpeg '+id+'_'+map+'_'+name+' 100','Test_RunFrame');
        if (smoke) {
            shot('smoke');
            script.push('Test_Wait 0.4','echo CAMPAIGN_END_'+map);
            return;
        }
        shot('spawn');
        script.push('+forward','Test_Wait 0.75','-forward');
        if (!quick) shot('walk');
        script.push('+right','Test_Wait 0.65','-right');
        if (!quick) shot('turn');
        script.push(quick ? 'Test_Wait 0.5' : 'Test_Wait 2');
        shot('settled');
        script.push('Test_Wait 0.4','echo CAMPAIGN_END_'+map);
    });
    script.push('echo CAMPAIGN_VISUAL_END','disconnect','Test_Wait 1','quit');
    return {id, route, frames:smoke ? ['smoke'] : quick ? ['spawn','settled'] : frames, scenario:script.join('\n')};
}

function smokePlan(id) { return plan(id,[...smokeRoute],true); }
function fixturePlan(id) { return plan(id,[...smokeRoute],true,true); }

function verifyRefresh(log) {
    const events = log.split(/\r?\n/).map(s=>s.trimEnd())
        .filter(s=>/^(FIXTURE_REFRESH_|Map: |Addons: read-only (refresh|list) )/.test(s));
    const start=events.indexOf('FIXTURE_REFRESH_1'), second=events.indexOf('FIXTURE_REFRESH_2');
    const end=events.indexOf('FIXTURE_REFRESH_END');
    assert.deepEqual(events.filter(s=>s.startsWith('FIXTURE_REFRESH_')),
        ['FIXTURE_REFRESH_1','FIXTURE_REFRESH_2','FIXTURE_REFRESH_END']);
    assert(end<events.findIndex(s=>s.startsWith('Map: ')), 'Refresh must finish before entering the campaign');
    assert(!/^Addons: (?:skipped VPK|unsupported local entry|read-only refresh deferred|cannot open local list)/m.test(log),
        'Fixture was not loaded completely');
    assert.equal(second-start,2,'Missing or duplicate first refresh');
    assert.equal(end-second,2,'Missing or duplicate second refresh');
    const first = /^Addons: read-only (?:list .+, accepted=(\d+) skipped=0|refresh reused=(\d+))$/.exec(events[start+1]);
    const reused = /^Addons: read-only refresh reused=(\d+)$/.exec(events[second+1]);
    assert(first && reused && Number(reused[1])>0 && Number(first[1] ?? first[2])===Number(reused[1]),
        'Second refresh must reuse all fixture mounts');
    return Number(reused[1]);
}

function highVideo(bytes) {
    let value=bytes.toString('latin1');
    for (const [key,level] of [['gpu_level',3],['gpu_mem_level',2]]) {
        const field=new RegExp('^([ \\t]*"setting\\.'+key+'"[ \\t]+")-?\\d+("[ \\t]*)$','gmi');
        assert.equal([...value.matchAll(field)].length,1,'Missing or repeated '+key);
        value=value.replace(field,(_,before,after)=>before+level+after);
    }
    return Buffer.from(value,'latin1');
}

function submissions(game) {
    const stops=game.split(/\r?\n/).filter(line=>line.includes('DX11: device stopped'));
    assert(stops.length,'Missing DX11 shutdown evidence');
    return stops.map(line=>{
        const match=/^DX11: device stopped, frames ([1-9]\d*), submitted ([1-9]\d*), failed 0, distinct failures 0, rejected batches 0\.$/.exec(line);
        assert(match,'Invalid DX11 shutdown or failed draws: '+line);
        return {frames:Number(match[1]),submitted:Number(match[2])};
    });
}

function assertDevice(log) {
    const failure=log.match(/DX11: (?:failed |rejected batch |unsupported |invalid |DrawMesh requires |RenderPass requires |unfinished pass |cannot upload texture|.*\bfailed \(HRESULT)[^\r\n]*/i);
    assert(!failure, 'DX11 submission error: '+failure?.[0]);
    assert(!/DXGI_ERROR_DEVICE_|device (removed|lost|hung|reset)|DX11(?:[: ]+)Present failed|0x887a000[567]/i.test(log),
        'DX11 device or Present error');
}

function verifyLog(log, batch, size) {
    assertDevice(log);
    assert(!/^Unknown command: |^PBR_(PACK|DDS) |^DX11_PBR draw=|DX11: cannot upload texture|AN ERROR HAS OCCURR?ED|column = \(\d+\) : error |^Host_Error|^Fatal error/im.test(log),'Script, renderer or resource error');
    // JPEG compression can complete on a later map. Match the entire batch by capture identity.
    const lines = log.split(/\r?\n/).map(s=>s.trimEnd());
    const events = lines.filter(s=>/^(Map: |CAMPAIGN_|setpos )/.test(s));
    const pending = new Set(batch.route.flatMap(map=>batch.frames.map(frame=>batch.id+'_'+map+'_'+frame+'.jpg')));
    for (const line of lines) {
        if (!line.startsWith("Wrote 'screenshots/cv_")) continue;
        const match = /^Wrote 'screenshots\/([^']+)':.*?\((\d+x\d+)\)/.exec(line);
        assert(match && match[2]===size && pending.delete(match[1]),'Unexpected or duplicate capture: '+line);
    }
    assert.equal(pending.size,0,'Missing captures: '+[...pending].join(', '));
    let index = 0;
    const expect = s => assert.equal(events[index++],s);
    const results = batch.route.map(map=>{
        expect('Map: '+map);
        expect('CAMPAIGN_BEGIN_'+map);
        const poses = {};
        for (const frame of batch.frames) {
            const pose = events[index++];
            assert.match(pose,/^setpos [\d.eE+-]+ [\d.eE+-]+ [\d.eE+-]+;setang [\d.eE+-]+ [\d.eE+-]+ [\d.eE+-]+$/);
            poses[frame] = pose.replace(';setang','').split(' ').slice(1).map(Number);
            assert(poses[frame].every(Number.isFinite),'Invalid camera');
        }
        expect('CAMPAIGN_END_'+map);
        if (batch.frames.length === 1) return {map, poses, captured:true};
        const {spawn,walk=poses.settled,turn=poses.settled} = poses;
        const distance = Math.hypot(walk[0]-spawn[0],walk[1]-spawn[1]);
        const yaw = Math.abs(((turn[4]-(poses.walk || spawn)[4]+540)%360)-180);
        return {map, poses, distance, yaw, motionObserved:distance>=8 && yaw>=60};
    });
    expect('CAMPAIGN_VISUAL_END');
    assert.equal(index,events.length,'Unexpected extra evidence');
    return results;
}

function verify(root, id, quality, size, route, smoke=false, fixture=null, quick=false, addon=false) {
    const batch = plan(id, route, smoke, !!fixture, quick, addon);
    if (quality==='3') {
        batch.scenario=batch.scenario.replaceAll('echo CAMPAIGN_BEGIN_', 'mat_info\nmat_configcurrent\necho CAMPAIGN_BEGIN_');
        const preset=fs.readFileSync(path.join(root,'requested-video.txt'));
        assert.deepEqual(preset,highVideo(preset),'Wrong isolated video preset');
        const saved=fs.readFileSync(path.join(root,'after-video.txt'));
        assert.deepEqual(saved,highVideo(saved),'Wrong video preset after shutdown');
    } else {
        assert(!fs.existsSync(path.join(root,'requested-video.txt')),'Unexpected high preset');
    }
    assert(['0','3'].includes(quality) && /^(1280x720|2560x1440)$/.test(size),'Invalid preset or size');
    const read = file => fs.readFileSync(path.join(root,file),'utf8').replace(/\r\n/g,'\n').trimEnd();
    assert.equal(read('scenario.txt'),batch.scenario);
    assert.equal(read('exit.txt'),'0');
    const [width,height] = size.split('x');
    const addons = fixture ? '-readonlyaddons "'+fixture+'"' : '-localbaseline';
    assert.equal(read('args.txt'),'-game left4dead2 '+addons+' -insecure -windowed -noborder -w '+width+
        ' -h '+height+' -novid -nojoy -nomouse -nobreakpad -testscript '+id+
        '.txt -condebug -perfbackground -dx11stats +sv_lan 1');
    const manifest = read('hashes.csv');
    assert.equal(read('after.csv'),manifest,'Modules changed during capture');
    const [header,...files] = manifest.split('\n');
    assert.equal(header,'"Algorithm","Hash","Path"');
    const modules = files.map(row=>{
        const parsed = /^"SHA256","([a-fA-F0-9]{64})","([^"]+)"$/.exec(row);
        assert(parsed,'Invalid module hash');
        return path.win32.basename(parsed[2]);
    });
    const required=['client.dll','engine.dll','materialsystem.dll','server.dll','shaderapidx11.dll','stdshader_dx9.dll'];
    // Read historical captures from before the external shader archive.
    if (modules.includes('dx11_sm5.bin')) required.push('dx11_sm5.bin');
    assert.deepEqual(modules.sort(),required.sort());
    const game = read('game.log'), log = read('console.log');
    assertDevice(game);
    const devices=submissions(game);
    if (quality==='3') {
        // gpu_level and gpu_mem_level are video settings, not console commands.
        // Verify the material system's active config between each map and pose.
        const events=log.split(/\r?\n/).map(line=>line.trimEnd()).filter(line=>
            /^(Map: |DX11: .* vendor [\da-f]+ device |shadowdepthtexture: |CAMPAIGN_BEGIN_)/i.test(line));
        for (const map of route) {
            assert.equal(events.shift(),'Map: '+map);
            assert.match(events.shift(),/^DX11: .+ vendor [\da-f]+ device [\da-f]+, driver \d+, VRAM \d+ MiB, \d+x\d+$/i);
            assert.equal(events.shift(),'shadowdepthtexture: true','Depth shadows disabled or missing on '+map);
            assert.equal(events.shift(),'CAMPAIGN_BEGIN_'+map);
        }
        assert.equal(events.length,0,'Unexpected high preset evidence');
    }
    if (fs.existsSync(path.join(root,'game.err'))) assertDevice(read('game.err'));
    if (smoke || quick) {
        assert(/DX11: adapter \d+ .+$/m.test(game) && !/DX11: adapter .*(WARP|Microsoft Basic Render Driver)/im.test(game),'Missing hardware adapter');
        assert(/^DX11: feature level 11_[01], swap chain /m.test(game),'Missing DX11 device');
    }
    assert.deepEqual(game.match(/^ShaderAPI: connected .+$/gm),['ShaderAPI: connected shaderapidx11.dll']);
    assert(game.includes('DX11: first Present succeeded ('+size+')'),'Wrong frame size');
    const results = verifyLog(log,batch,size);
    for (const {map} of results) {
        const dir = path.join(root,map);
        for (const name of batch.frames) {
            const data = fs.readFileSync(path.join(dir,name+'.jpg'));
            assert(data.length>4 && data.readUInt16BE()===0xffd8 && data.readUInt16BE(data.length-2)===0xffd9,'Missing JPEG data');
        }
    }
    return {id,quality:Number(quality),size,devices,results,...(fixture ? {fixture,refreshReused:verifyRefresh(log)} : {})};
}

function verifySmoke(root,id,quality,size) {
    return verify(root,id,quality,size,smokeRoute,true);
}

function verifyFixture(root,id,quality,size,fixture) {
    assert(fixture && path.isAbsolute(fixture),'Missing absolute fixture directory');
    return verify(root,id,quality,size,smokeRoute,true,fixture);
}

module.exports = {highVideo,submissions,campaigns,plan,smokePlan,fixturePlan,verifyRefresh,verifyLog,verify,verifySmoke,verifyFixture,verifyCampaign: verify};
if (require.main === module) {
    const [command,...args] = process.argv.slice(2);
    if (command === 'highVideo') console.log(highVideo(fs.readFileSync(args[0])).toString('base64'));
    else if (command === 'campaigns') console.log(JSON.stringify(campaigns()));
    else if (command === 'quick') console.log(JSON.stringify(plan(args[0],args.slice(1),false,false,true)));
    else if (command === 'verifyQuick') console.log(JSON.stringify(verify(...args.slice(0,4),args.slice(4),false,null,true),null,2));
    else if (command === 'plan') console.log(JSON.stringify(plan(args[0],args.slice(1))));
    else if (command === 'smoke') console.log(JSON.stringify(smokePlan(args[0])));
    else if (command === 'addon') console.log(JSON.stringify(plan(args[0],args.slice(1),true,true,false,true)));
    else if (command === 'verifyAddon') console.log(JSON.stringify(verify(...args.slice(0,4),args.slice(5),true,args[4],false,true),null,2));
    else if (command === 'fixture') console.log(JSON.stringify(fixturePlan(args[0])));
    else if (command === 'verify') console.log(JSON.stringify(verify(...args.slice(0,4),args.slice(4)),null,2));
    else if (command === 'verifySmoke') console.log(JSON.stringify(verifySmoke(...args.slice(0,4)),null,2));
    else if (command === 'verifyFixture') console.log(JSON.stringify(verifyFixture(...args.slice(0,5)),null,2));
    else throw Error('Unknown campaign operation');
}
