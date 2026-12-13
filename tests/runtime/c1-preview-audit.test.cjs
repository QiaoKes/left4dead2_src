'use strict';
const test=require('node:test');
const assert=require('node:assert/strict');
const {reconcile}=require('../../scripts/c1-preview-audit.cjs');

function sample() {
    const shared=Array.from({length:31},(_,i)=>({material:'stock/'+i,status:'drawn'}));
    const tiles=[];
    const scenarios=['c1m1_hotel','c1m2_streets','c1m3_mall','c1m4_atrium'].map((name,i)=>{
        const patches=Array.from({length:[0,0,6,18][i]},(_,j)=>({
            material:'maps/'+name+'/tile/'+j,status:j<[0,0,4,6][i]?'drawn':'bound'}));
        tiles.push(...patches);
        const selected=[...shared,...patches].map(({material})=>({material,match:true,faces:2}));
        return {name,selected,summary:{eligible:selected.length,patchVariants:patches.length}};
    });
    const quick={drawn:41,uploads:50,rows:[...shared,...tiles],boundOnly:tiles.filter(r=>r.status==='bound').map(r=>r.material)};
    const route={rows:tiles.map(({material})=>({material,status:'drawn',ibl:[1]})).reverse()};
    return [quick,route,scenarios];
}

test('tile overlap counts each material once and credits only misses to its map',()=>{
    const result=reconcile(...sample());
    assert.deepEqual([result.quickDraws,result.overlap,result.added.length,result.union],[41,10,14,55]);
    assert.deepEqual(result.byMap.map(s=>s.extraPatches),[0,0,2,12]);
    assert.deepEqual(result.byMap.map(s=>s.extraPatchFaces),[0,0,4,24]);
});

test('reordered names are allowed but substitutes, stale dependencies and absent draws fail',()=>{
    for (const mutate of [
        (q,t)=>t.rows[0].material=t.rows[1].material,
        (q,t)=>t.rows[0].status='bound',
        (q,t)=>t.rows[1].ibl=[0],
        q=>q.rows[0].status='bound',
        q=>q.boundOnly.pop(),
        (q,t,s)=>s[0].selected[0].match=false,
        (q,t,s)=>s[2].selected[31].material=s[3].selected[31].material
    ]) {
        const args=sample();
        mutate(...args);
        assert.throws(()=>reconcile(...args));
    }
});
