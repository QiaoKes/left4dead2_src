'use strict';
const assert=require('node:assert/strict');
const {test}=require('node:test');
const fs=require('node:fs');
const path=require('node:path');
const os=require('node:os');
const {spawnSync}=require('node:child_process');
const {inspect,inspectNegativeControl}=require('../../scripts/c1-campaign-evidence.cjs');
const event=name=>'Server event "'+name+'", Tick 42:';
const map=name=>'C1_AUDIT map='+name+' cheats=0 ever=0 lan=1 scripted=0 coop=1\nMap: '+name;
const play='C1_ALARM play tick=8',fade='C1_ALARM fade button=381 tick=15',stop='C1_ALARM stop tick=41';
const player=(phase,name)=>'C1_PLAYER '+phase+' map='+name+' userid=12 character=2 alive=1 health=70 buffer=4.125 aid=0 pills=15';
const transfer=(from,to)=>[event('map_transition'),player('save',from),map(to),player('restore',to)].join('\n');
const log=[map('c1m1_hotel'),transfer('c1m1_hotel','c1m2_streets'),transfer('c1m2_streets','c1m3_mall'),
    event('explain_mall_alarm'),play,event('player_use'),'- "userid" = "12"','- "targetid" = "381"',
    fade,'Initiating Crescendo Cooldown',stop,transfer('c1m3_mall','c1m4_atrium'),
    event('finale_start'),event('gascan_pour_completed'),'- "userid" = "19"',
    event('finale_vehicle_leaving'),'- "survivorcount" = "3"',
    event('finale_win'),'- "map_name" = "c1m4_atrium"','- "difficulty" = "2"'].join('\n');
test('finale requires native payloads and nondecreasing server ticks in the winning round',()=>{
    assert.equal(inspect(log).survivors,3);
    const pour=event('gascan_pour_completed');
    for (const field of ['- "userid" = "19"','- "survivorcount" = "3"','- "map_name" = "c1m4_atrium"']) {
        assert.throws(()=>inspect(log.replace(field,'')));
        assert.throws(()=>inspect(log.replace(field,field.replace(/"[^"]+"$/,'"0"'))));
    }
    assert.throws(()=>inspect(log.replace('"c1m4_atrium"','"c2m5_concert"')),/finale map/);
    assert.throws(()=>inspect(log.replace(pour,pour.replace('42','43'))),/ticks/);
    const retry=[event('finale_start').replace('42','1500'),event('round_start'),event('finale_start')].join('\n');
    assert.equal(inspect(log.replace(event('finale_start'),retry)).pours,1);
});
test('C1 uses server events and retains a manual review list',()=>{
    assert.equal(inspect(log.replaceAll('\n','\r\n')).pours,1);
    assert(inspect(log).review.includes('audible alarm fade'));
    assert.equal(inspect(log).buttonUseEvent,true);
    assert.equal(inspect(log).alarmStopped,true);
    assert.equal(inspect(log).cooldownScript,true);
    assert.equal(inspect(log.replace(event('explain_mall_alarm'),'')).instructorEvent,false);
    assert.equal(inspect(log.replace('targetid','other')).buttonUseEvent,false);
});
test('checkpoint snapshots pair session users and report changes without rejecting respawns',()=>{
    const restored=player('restore','c1m2_streets');
    const early=log.replace(map('c1m2_streets')+'\n'+restored,restored+'\n'+map('c1m2_streets'));
    const changed=early.replace('alive=1 health=70 buffer=4.125 aid=0','alive=0 health=-1 buffer=0.000 aid=12');
    const report=inspect(changed);
    assert.equal(report.transfers.length,3);
    const first=report.transfers[0].players[0];
    assert.equal(first.userid,12);
    assert.deepEqual(first.changed,['alive','health','buffer','aid']);
    assert.equal(first.save.health,-1);
    assert.equal(first.restore.buffer,4.125);
    assert.deepEqual(report.transfers[1].players[0].changed,[]);
});
test('each checkpoint needs matching observations even when the campaign ends',()=>{
    const saved=player('save','c1m1_hotel'),restored=player('restore','c1m2_streets');
    const late=log.replace(saved+'\n','').replace('Map: c1m2_streets',saved+'\nMap: c1m2_streets');
    assert.throws(()=>inspect(late),/after server changed maps/);
    for (const bad of [log.replace(restored,''),log.replace(/^C1_PLAYER .*\n/gm,''),
        log.replace(saved,saved+'\n'+saved.replace('userid=12','userid=13'))])
        assert.throws(()=>inspect(bad),e=>e.partial?.finaleWon && /交接证据不足/.test(e.message));
    for (const bad of [log.replace(saved,''),log.replace(restored,restored+'\n'+restored),
        log.replace(restored,restored.replace('userid=12','userid=13')),
        log.replace(restored,restored.replace('c1m2_streets','c1m3_mall')),
        log.replace(saved,saved.replace('health=70','health=?')),saved+'\n'+log])
        assert.throws(()=>inspect(bad));
});
test('server round starts before the next client map do not erase completed chapters',()=>{
    for (const boundary of ['', '---- Host_Changelevel ----\n']) {
        const overlap=log.replaceAll(event('map_transition')+'\n',
            event('map_transition')+'\n'+boundary+event('round_start')+'\n');
        assert.equal(inspect(overlap).transitions,3);
        assert.throws(()=>inspect(overlap.replace(event('map_transition'),event('map_transition')+'\n'+event('map_transition'))));
    }
});
test('missing alarm is inconclusive even when the ending is complete',()=>{
    const noAlarm=log.replace(play,'');
    for (const bad of [noAlarm,log.replace(play,play+'\n'+event('round_start'))]) {
        assert.throws(()=>inspect(bad),error=>{
            assert.match(error.message,/警报触发证据不足/);
            assert.equal(error.partial.alarmTriggered,null);
            assert.equal(error.partial.finaleWon,true);
            return true;
        });
    }
});
test('alarm shutdown requires the button and completed fade on the same round',()=>{
    for (const bad of [log.replace(stop,''),log.replace(fade,''),log.replace(stop,'C1_ALARM stop tick=15'),
        log.replace(stop,stop+'\n'+play),log.replace(fade,fade+'\n'+event('round_start')),
        log.replace(play,'').replace('Map: c1m3_mall',play+'\nMap: c1m3_mall')])
        assert.throws(()=>inspect(bad));
});
test('campaign requires four local coop snapshots, no script, no transient cheats',()=>{
    for (const key of ['cheats=0','ever=0','lan=1','scripted=0','coop=1']) {
        assert.throws(()=>inspect(log.replace(key,key.slice(0,-1)+(key.endsWith('0')?'1':'0'))));
    }
    assert.throws(()=>inspect(log.replace(/^C1_AUDIT[^\n]*\n/,'')));
    assert.throws(()=>inspect(log+'\nC1_AUDIT cheat_activation'));
    const cvar=value=>event('server_cvar')+'\n- "cvarname" = "sv_cheats"\n- "cvarvalue" = "'+value+'"\n';
    assert.throws(()=>inspect(cvar(1)+cvar(0)+log));
    assert.equal(inspect(cvar(0)+log).cheatActivationSeen,false);
});
test('C1 rejects camera runs, missing evidence, stale rounds and client echoes',()=>{
    for (const bad of ['C1_QUICK_END\n'+log,log+ '\n'+log,log.replace('Server event','Game event'),
        log.replace(play,'other'),log.replace('gascan_pour_completed','other'),
        log.replace(event('finale_win'),event('round_start')+'\n'+event('finale_win')),
        log.replace('finale_vehicle_leaving','other'),log.replace('finale_win','other')]) assert.throws(()=>inspect(bad));
});
test('the CLI never reports partial evidence as a passing campaign',t=>{
    const dir=fs.mkdtempSync(path.join(os.tmpdir(),'campaign-evidence-'));
    const file=path.join(dir,'session.log');
    t.after(()=>{ fs.unlinkSync(file); fs.rmdirSync(dir); });
    fs.writeFileSync(file,log.replace(play,''));
    const run=spawnSync(process.execPath,[require.resolve('../../scripts/c1-campaign-evidence.cjs'),file],{encoding:'utf8'});
    assert.equal(run.status,1);
    assert.equal(run.stdout,'');
    const report=JSON.parse(run.stderr);
    assert.equal(report.passed,false);
    assert.equal(report.partial.alarmTriggered,null);
});
test('negative control proves scripted alarm actuation but cannot pass as gameplay',()=>{
    const probe=[map('c1m3_mall').replace('scripted=0','scripted=1'),event('round_start'),
        'C1_AUDIT cheat_activation',event('server_cvar'),'- "cvarname" = "sv_cheats"','- "cvarvalue" = "1"',
        play,fade,'Initiating Crescendo Cooldown',stop,'C1_AUDIT_PROBE_END'].join('\r\n');
    assert.deepEqual(inspectNegativeControl(probe),{
        negativeControl:true,campaignAccepted:false,cooldownScript:true,button:381,ticks:[8,15,41]});
    assert.throws(()=>inspect(probe),/Unexpected campaign state/);
    for (const bad of [probe.replace('scripted=1','scripted=0'),probe.replace(event('round_start'),''),
        probe.replace('C1_AUDIT cheat_activation',''),probe.replace(stop,''),probe.replace(stop,'C1_ALARM stop tick=14'),
        probe.replace('sv_cheats','other'),probe.replace('Initiating Crescendo Cooldown',''),
        probe.replace('C1_AUDIT_PROBE_END',''),probe+'\nAN ERROR HAS OCCURRED'])
        assert.throws(()=>inspectNegativeControl(bad));
});

test('rejects the client VM spelling and compiler failures even with complete events',()=>{
    for (const error of ["AN ERROR HAS OCCURED [the index 'SetPose' does not exist]",
        'AN ERROR HAS OCCURRED [failure]', 'unnamed line = (1) column = (83) : error expression expected']) {
        assert.throws(()=>inspect(log+'\n'+error));
    }
});
