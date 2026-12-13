'use strict';
const assert=require('node:assert/strict');
const {test}=require('node:test');
const fs=require('node:fs');
const path=require('node:path');
const os=require('node:os');
const {spawnSync}=require('node:child_process');
const {inspect}=require('../../scripts/c1-campaign-evidence.cjs');
const event=name=>'Server event "'+name+'", Tick 42:';
const log=['Map: c1m1_hotel',event('map_transition'),'Map: c1m2_streets',event('map_transition'),
    'Map: c1m3_mall',event('explain_mall_alarm'),event('map_transition'),'Map: c1m4_atrium',
    event('finale_start'),event('gascan_pour_completed'),event('finale_vehicle_leaving'),event('finale_win')].join('\n');
test('C1 uses server events and retains a manual review list',()=>{
    assert.equal(inspect(log.replaceAll('\n','\r\n')).pours,1);
    assert(inspect(log).review.includes('alarm shutoff'));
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
    const noAlarm=log.replace(event('explain_mall_alarm'),'');
    for (const bad of [noAlarm,
        noAlarm.replace('Map: c1m3_mall',event('explain_mall_alarm')+'\nMap: c1m3_mall'),
        noAlarm.replace('Map: c1m4_atrium',event('explain_mall_alarm')+'\nMap: c1m4_atrium'),
        log.replace(event('explain_mall_alarm'),event('explain_mall_alarm')+'\n'+event('round_start'))]) {
        assert.throws(()=>inspect(bad),error=>{
            assert.match(error.message,/警报触发证据不足/);
            assert.equal(error.partial.alarmTriggered,null);
            assert.equal(error.partial.finaleWon,true);
            return true;
        });
    }
});
test('C1 rejects camera runs, missing evidence, stale rounds and client echoes',()=>{
    for (const bad of ['C1_QUICK_END\n'+log,log+ '\n'+log,log.replace('Server event','Game event'),
        log.replace('explain_mall_alarm','other'),log.replace('gascan_pour_completed','other'),
        log.replace(event('finale_win'),event('round_start')+'\n'+event('finale_win')),
        log.replace('finale_vehicle_leaving','other'),log.replace('finale_win','other')]) assert.throws(()=>inspect(bad));
});
test('the CLI never reports partial evidence as a passing campaign',t=>{
    const dir=fs.mkdtempSync(path.join(os.tmpdir(),'campaign-evidence-'));
    const file=path.join(dir,'session.log');
    t.after(()=>{ fs.unlinkSync(file); fs.rmdirSync(dir); });
    fs.writeFileSync(file,log.replace(event('explain_mall_alarm'),''));
    const run=spawnSync(process.execPath,[require.resolve('../../scripts/c1-campaign-evidence.cjs'),file],{encoding:'utf8'});
    assert.equal(run.status,1);
    assert.equal(run.stdout,'');
    const report=JSON.parse(run.stderr);
    assert.equal(report.passed,false);
    assert.equal(report.partial.alarmTriggered,null);
});
