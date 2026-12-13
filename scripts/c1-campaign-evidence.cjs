'use strict';
// Read one local campaign recorded with +net_showevents 2. Client echoes
// and scripted camera runs cannot stand in for server-side transitions.
const fs = require('node:fs');
const assert = require('node:assert/strict');
const maps = ['c1m1_hotel','c1m2_streets','c1m3_mall','c1m4_atrium'];

function inspect(log) {
    const chapters=[];
    for (const raw of log.split(/\r?\n/)) {
        const line=raw.trim();
        assert(!/^(?:C1_(?:c1m|QUICK)|CYCLE_|(?:\]\s*)?(?:changelevel|director_stop|god|noclip|sv_cheats\s+1)\b)/i.test(line),'Scripted or assisted run');
        const map=/^Map: (\S+)/.exec(line);
        if (map) chapters.push({map:map[1],events:[],loading:false});
        const chapter=chapters.at(-1);
        if (!chapter) continue;
        if (line==='---- Host_Changelevel ----') chapter.loading=true;
        const event=/^Server event "(\w+)", Tick (\d+):$/.exec(line);
        if (!event) continue;
        const name=event[1];
        // The new server round can start before the client prints the next Map: line.
        // Never credit loading-time events to either chapter.
        if (chapter.loading) {
            assert.notEqual(name,'map_transition',chapter.map+' duplicate or late transition');
            continue;
        }
        if (name==='round_start') chapter.events=[];
        if (['map_transition','explain_mall_alarm','finale_start','gascan_pour_completed',
            'finale_vehicle_leaving','finale_win'].includes(name)) chapter.events.push(name);
        if (name==='map_transition') chapter.loading=true;
    }
    assert.deepEqual(chapters.map(c=>c.map),maps,'Expected one continuous C1 campaign');
    for (const {map,events} of chapters.slice(0,3)) {
        assert.equal(events.filter(e=>e==='map_transition').length,1,map+' transition missing or duplicated');
    }
    const mall=chapters[2].events;
    const alarmTriggered=mall.includes('explain_mall_alarm');
    const end=chapters[3].events;
    const start=end.indexOf('finale_start'),leave=end.indexOf('finale_vehicle_leaving'),win=end.indexOf('finale_win');
    assert(start>=0 && leave>start && win>leave,'Incomplete finale');
    const pours=end.slice(start+1,leave).filter(e=>e==='gascan_pour_completed').length;
    assert(pours>0,'Missing fuel delivery');
    const result={transitions:3,alarmTriggered:alarmTriggered ? true : null,pours,vehicleLeft:true,finaleWon:true,
        review:['alarm shutoff','normal Director and collision','visual continuity']};
    if (!alarmTriggered) {
        const error=new Error('商场警报触发证据不足，缺少服务端 explain_mall_alarm。请核对教学事件监听和本轮日志。');
        error.partial=result;
        throw error;
    }
    return result;
}
if (require.main===module) {
    try {
        console.log(JSON.stringify(inspect(fs.readFileSync(process.argv[2],'utf8')),null,2));
    } catch (error) {
        console.error(JSON.stringify({passed:false,error:error.message,partial:error.partial},null,2));
        process.exitCode=1;
    }
}
module.exports={inspect};
