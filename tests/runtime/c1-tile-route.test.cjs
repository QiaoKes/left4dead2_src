'use strict';
const test=require('node:test');
const assert=require('node:assert/strict');
const fs=require('node:fs');
const path=require('node:path');
const {cameras,positions}=require('../../scripts/c1-tile-route.cjs');
const script=fs.readFileSync(path.join(__dirname,'c1_tile_route.txt'),'utf8').replaceAll('\r','');
const shots=cameras(script);

function transcript() {
    const lines=[];
    let map;
    for (const shot of shots) {
        if (map!==shot.map) lines.push('Map: '+(map=shot.map));
        const [x,y,z,p,a]=shot.pose;
        lines.push('TILE_'+shot.id+' ','setpos '+[x,y,z+62].join(' ')+';setang '+[p,a-360,0].join(' '));
    }
    return [...lines,'TILE_ROUTE_END '].join('\r\n');
}

test('route is a separate two-map camera script with distinct shots',()=>{
    assert.deepEqual(['c1m3_mall','c1m4_atrium'].map(map=>shots.filter(s=>s.map===map).length),[7,13]);
    assert.deepEqual(cameras(script.replaceAll('\n','\r\n')),shots);
    assert.throws(()=>cameras(script.replace('jpeg mall_hall','jpeg mall_lower')));
    assert.throws(()=>cameras(script.replaceAll('mall_lower','mall_corner')));
    assert.throws(()=>cameras(script.replace('map c1m3_mall','map c1m1_hotel')));
});

test('route verifies eye height, angle wrapping, marker order and complete map sequence',()=>{
    const log=transcript();
    positions(log,shots);
    for (const changed of [
        log.replace('TILE_ROUTE_END',''),log.replace('TILE_mall_hall','TILE_mall_upper'),
        log.replace('2464 -160 98','2464 -160 36'),log.replace('9 -450 0','10 -450 0'),
        log.replace('Map: c1m4_atrium','Map: c1m3_mall'),log.replace('setpos','invalid')
    ]) assert.throws(()=>positions(changed,shots));
});
