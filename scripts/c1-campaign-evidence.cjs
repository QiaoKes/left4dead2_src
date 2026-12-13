'use strict';
// Read one local campaign recorded with -c1audit -condebug. Client echoes
// and scripted camera runs cannot stand in for server-side transitions.
const fs = require('node:fs');
const assert = require('node:assert/strict');
const maps = ['c1m1_hotel','c1m2_streets','c1m3_mall','c1m4_atrium'];

function recordPlayer(line,transfers,serverMap) {
    const match=/^C1_PLAYER (save|restore) map=(\w+) userid=([1-9]\d*) character=(\d+) alive=([01]) health=(-?\d+) buffer=(-?\d+\.\d{3}) aid=(\d+) pills=(\d+)$/.exec(line);
    assert(match,'Malformed checkpoint observation: '+line);
    const [,phase,map,user,character,alive,health,buffer,aid,pills]=match;
    const transfer=transfers.at(-1);
    assert(transfer && map===(phase==='save' ? transfer.from : transfer.to),'Wrong checkpoint map or phase');
    const state={character:+character,alive:alive==='1',health:+health,buffer:+buffer,aid:+aid,pills:+pills};
    const player=transfer.players.find(p=>p.userid===+user);
    if (phase==='save') {
        assert.equal(map,serverMap,'Player save after server changed maps');
        assert(!player && !transfer.players.some(p=>p.restore),'Duplicate or late player save');
        transfer.players.push({userid:+user,save:state});
    } else {
        assert(player && !player.restore,'Missing player save or duplicate restore');
        player.restore=state;
        player.changed=Object.keys(state).filter(k=>player.save[k]!==state[k]);
    }
}

function inspect(log) {
    assert.doesNotMatch(log,/AN ERROR HAS OCCURR?ED|column = \(\d+\) : error |^SCRIPT ERROR|^FATAL ERROR/im);
    const chapters=[];
    const transfers=[];
    const finale=[];
    const lines=log.split(/\r?\n/).map(x=>x.trim());
    let pendingMap;
    for (let i=0;i<lines.length;i++) {
        const line=lines[i];
        // A server restore can precede the client's next Map: line.
        if (line.startsWith('C1_PLAYER ')) recordPlayer(line,transfers,pendingMap ?? chapters.at(-1)?.map);
        assert(!/^(?:C1_(?:c1m|QUICK|AUDIT_PROBE)|CYCLE_|(?:\]\s*)?(?:changelevel|director_stop|god|noclip|sv_cheats\s+1)\b)/i.test(line),'Scripted or assisted run');
        if (line.startsWith('C1_AUDIT ')) {
            const state=/^C1_AUDIT map=(\w+) cheats=0 ever=0 lan=1 scripted=0 coop=1$/.exec(line);
            assert(state && !pendingMap,'Unexpected campaign state: '+line);
            pendingMap=state[1];
        }
        const map=/^Map: (\S+)/.exec(line);
        if (map) {
            assert.equal(pendingMap,map[1],'Missing matching server state for '+map[1]);
            pendingMap=undefined;
            chapters.push({map:map[1],events:[],loading:false,alarm:[],uses:new Set()});
        }
        const event=/^Server event "(\w+)", Tick (\d+):$/.exec(line);
        const fields=Object.create(null);
        if (event && ['server_cvar','player_use','gascan_pour_completed','finale_vehicle_leaving','finale_win'].includes(event[1])) {
            for (let j=i+1;j<lines.length;j++) {
                const pair=/^- "(\w+)" = "(.*)"$/.exec(lines[j]);
                if (!pair) break;
                fields[pair[1]]=pair[2];
            }
            if (fields.cvarname==='sv_cheats') assert.equal(Number(fields.cvarvalue),0,'Server enabled cheats');
        }
        const chapter=chapters.at(-1);
        if (!chapter) continue;
        if (line==='---- Host_Changelevel ----') chapter.loading=true;
        if (line==='Initiating Crescendo Cooldown' && chapter.map===maps[2] && !chapter.loading)
            chapter.events.push('mall_cooldown_script');
        if (line.startsWith('C1_ALARM ')) {
            const alarm=/^C1_ALARM (play|fade button=([1-9]\d*)|stop) tick=(\d+)$/.exec(line);
            assert(alarm && chapter.map===maps[2] && !chapter.loading,'Alarm outside active mall chapter');
            chapter.alarm.push({action:alarm[1].split(' ')[0],button:alarm[2],tick:Number(alarm[3])});
        }
        if (!event) continue;
        const name=event[1];
        // The new server round can start before the client prints the next Map: line.
        // Never credit loading-time events to either chapter.
        if (chapter.loading) {
            assert.notEqual(name,'map_transition',chapter.map+' duplicate or late transition');
            continue;
        }
        if (name==='round_start') {
            chapter.events=[];
            finale.length=0;
            chapter.alarm=[];
            chapter.uses.clear();
        }
        if (name==='player_use' && fields.targetid) chapter.uses.add(fields.targetid);
        if (chapter.map===maps[3] && ['finale_start','gascan_pour_completed','finale_vehicle_leaving','finale_win'].includes(name))
            finale.push({name,tick:Number(event[2]),fields});
        if (name==='map_transition' || name==='explain_mall_alarm') chapter.events.push(name);
        if (name==='map_transition') {
            chapter.loading=true;
            transfers.push({from:chapter.map,to:maps[chapters.length],players:[]});
        }
    }
    assert(!pendingMap,'Incomplete server load');
    assert.deepEqual(chapters.map(c=>c.map),maps,'Expected one continuous C1 campaign');
    for (const {map,events} of chapters.slice(0,3)) {
        assert.equal(events.filter(e=>e==='map_transition').length,1,map+' transition missing or duplicated');
    }
    const mall=chapters[2];
    const [play,fade,stop]=mall.alarm;
    const alarmTriggered=play?.action==='play';
    const alarmStopped=alarmTriggered && mall.alarm.length===3 && fade?.action==='fade' &&
        stop?.action==='stop' && play.tick<=fade.tick && fade.tick<stop.tick;
    const end=finale.map(e=>e.name);
    const start=end.indexOf('finale_start'),leave=end.indexOf('finale_vehicle_leaving'),win=end.indexOf('finale_win');
    assert(start>=0 && leave>start && win>leave,'Incomplete finale');
    // ConPrintEvent emits the native ModEvents.res payload after each server header.
    for (let i=start+1;i<=win;i++) assert(finale[i].tick>=finale[i-1].tick,'Finale server ticks went backwards');
    assert.equal(finale[win].fields.map_name,maps[3],'Wrong or missing finale map');
    const survivors=finale[leave].fields.survivorcount;
    assert(/^[1-9]\d*$/.test(survivors),'Missing evacuated survivors');
    const deliveries=finale.slice(start+1,leave).filter(e=>e.name==='gascan_pour_completed');
    for (const {fields} of deliveries) assert(/^[1-9]\d*$/.test(fields.userid),'Missing fuel delivery user');
    const pours=deliveries.length;
    assert(pours>0,'Missing fuel delivery');
    const result={transitions:3,cheatActivationSeen:false,alarmTriggered:alarmTriggered ? true : null,
        alarmStopped:alarmStopped ? true : null,instructorEvent:mall.events.includes('explain_mall_alarm'),
        buttonUseEvent:mall.uses.has(fade?.button),cooldownScript:mall.events.includes('mall_cooldown_script'),
        pours,survivors:Number(survivors),vehicleLeft:true,finaleWon:true,transfers,
        review:['checkpoint health and medical items','audible alarm fade','normal Director and collision','visual continuity']};
    if (!alarmStopped) {
        const error=new Error(alarmTriggered ? '商场警报关闭证据不足，需要同轮按钮淡出和服务端停声记录。' :
            '商场警报触发证据不足，需要服务端播放记录。');
        error.partial=result;
        throw error;
    }
    if (transfers.length!==3 || transfers.some(t=>!t.players.length || t.players.some(p=>!p.restore))) {
        const error=new Error('安全屋交接证据不足，需要每次过图前后的真人生还者状态。');
        error.partial=result;
        throw error;
    }
    return result;
}
function inspectNegativeControl(log) {
    assert.doesNotMatch(log,/AN ERROR HAS OCCURR?ED|column = \(\d+\) : error |^Unknown command: |^SCRIPT ERROR|^FATAL ERROR/im);
    const lines=log.split(/\r?\n/).map(x=>x.trim());
    const evidence=lines.filter(x=>/^(C1_AUDIT|C1_ALARM|Map: )/.test(x));
    const [state,map,cheat,play,fade,stop,done]=evidence;
    assert.equal(evidence.length,7,'Missing or duplicate probe markers: '+evidence.join(', '));
    assert.equal(state,'C1_AUDIT map=c1m3_mall cheats=0 ever=0 lan=1 scripted=1 coop=1');
    assert.equal(map,'Map: c1m3_mall');
    assert.equal(cheat,'C1_AUDIT cheat_activation');
    const start=/^C1_ALARM play tick=(\d+)$/.exec(play);
    const press=/^C1_ALARM fade button=([1-9]\d*) tick=(\d+)$/.exec(fade);
    const end=/^C1_ALARM stop tick=(\d+)$/.exec(stop);
    assert(start && press && end && +start[1]<+press[2] && +press[2]<+end[1],'Missing ordered alarm sequence');
    assert.equal(done,'C1_AUDIT_PROBE_END');
    assert(lines.some(x=>/^Server event "round_start", Tick \d+:$/.test(x)),'Missing server round');
    assert(lines.some((x,i)=>/^Server event "server_cvar", Tick \d+:$/.test(x) &&
        lines[i+1]==='- "cvarname" = "sv_cheats"' && lines[i+2]==='- "cvarvalue" = "1"'),'Missing native cheat notification');
    assert(lines.includes('Initiating Crescendo Cooldown'),'Original cooldown script did not run');
    assert.throws(()=>inspect(log),/Unexpected campaign state/);
    return {negativeControl:true,campaignAccepted:false,cooldownScript:true,button:Number(press[1]),ticks:[+start[1],+press[2],+end[1]]};
}
if (require.main===module) {
    try {
        const check=process.argv[3]==='--negative-control' ? inspectNegativeControl : inspect;
        console.log(JSON.stringify(check(fs.readFileSync(process.argv[2],'utf8')),null,2));
    } catch (error) {
        console.error(JSON.stringify({passed:false,error:error.message,partial:error.partial},null,2));
        process.exitCode=1;
    }
}
module.exports={inspect,inspectNegativeControl};
