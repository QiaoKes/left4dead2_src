'use strict';
// Read one local campaign recorded with +net_showevents 2. Client echoes
// and scripted camera runs cannot stand in for server-side transitions.
const fs = require('node:fs');
const assert = require('node:assert/strict');
const maps = ['c1m1_hotel','c1m2_streets','c1m3_mall','c1m4_atrium'];

function inspect(log) {
    const chapters=[];
    for (const line of log.split(/\r?\n/)) {
        assert(!/^(?:C1_(?:c1m|QUICK)|CYCLE_|(?:\]\s*)?(?:changelevel|director_stop|god|noclip|sv_cheats\s+1)\b)/i.test(line),'Scripted or assisted run');
        const map=/^Map: (\S+)/.exec(line);
        if (map) chapters.push({map:map[1],events:[]});
        const event=/^Server event "(\w+)", Tick (\d+):/.exec(line);
        if (!event || !chapters.length) continue;
        const chapter=chapters.at(-1);
        if (event[1]==='round_start') chapter.events=[];
        if (['map_transition','explain_mall_alarm','finale_start','gascan_pour_completed',
            'finale_vehicle_leaving','finale_win'].includes(event[1])) chapter.events.push(event[1]);
    }
    assert.deepEqual(chapters.map(c=>c.map),maps,'Expected one continuous C1 campaign');
    for (const {map,events} of chapters.slice(0,3)) {
        assert.equal(events.filter(e=>e==='map_transition').length,1,map+' transition missing or duplicated');
    }
    const mall=chapters[2].events;
    assert(mall.includes('explain_mall_alarm') && mall.indexOf('explain_mall_alarm')<mall.indexOf('map_transition'),'Missing mall alarm');
    const end=chapters[3].events;
    const start=end.indexOf('finale_start'),leave=end.indexOf('finale_vehicle_leaving'),win=end.indexOf('finale_win');
    assert(start>=0 && leave>start && win>leave,'Incomplete finale');
    const pours=end.slice(start+1,leave).filter(e=>e==='gascan_pour_completed').length;
    assert(pours>0,'Missing fuel delivery');
    return {transitions:3,alarmTriggered:true,pours,vehicleLeft:true,finaleWon:true,
        review:['alarm shutoff','normal Director and collision','visual continuity']};
}
if (require.main===module) console.log(JSON.stringify(inspect(fs.readFileSync(process.argv[2],'utf8')),null,2));
module.exports={inspect};
