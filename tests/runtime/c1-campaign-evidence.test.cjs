'use strict';
const assert=require('node:assert/strict');
const {test}=require('node:test');
const {inspect}=require('../../scripts/c1-campaign-evidence.cjs');
const event=name=>'Server event "'+name+'", Tick 42:';
const log=['Map: c1m1_hotel',event('map_transition'),'Map: c1m2_streets',event('map_transition'),
    'Map: c1m3_mall',event('explain_mall_alarm'),event('map_transition'),'Map: c1m4_atrium',
    event('finale_start'),event('gascan_pour_completed'),event('finale_vehicle_leaving'),event('finale_win')].join('\n');
test('C1 uses server events and retains a manual review list',()=>{
    assert.equal(inspect(log.replaceAll('\n','\r\n')).pours,1);
    assert(inspect(log).review.includes('alarm shutoff'));
});
test('C1 rejects camera runs, missing evidence, stale rounds and client echoes',()=>{
    for (const bad of ['C1_QUICK_END\n'+log,log+ '\n'+log,log.replace('Server event','Game event'),
        log.replace('explain_mall_alarm','other'),log.replace('gascan_pour_completed','other'),
        log.replace(event('finale_win'),event('round_start')+'\n'+event('finale_win')),
        log.replace('finale_vehicle_leaving','other'),log.replace('finale_win','other')]) assert.throws(()=>inspect(bad));
});
