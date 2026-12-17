'use strict';
const {test}=require('node:test');
const assert=require('node:assert/strict');
const {inspectPass,compare}=require('../../scripts/c1-density-evidence.cjs');
const stdout='ShaderAPI: connected shaderapidx11.dll\nDX11: static uploads 120 bytes, stream cache hits 100';
function visit(name) {
    const lines=['Map: c1m2_streets','DENSITY_BEGIN_'+name];
    for (const [i,shot] of ['empty','dense','marked','clear','removed'].entries()) {
        lines.push('DENSITY_CARTS '+[0,24,24,24,0][i]);
        if (i===2) for (let j=1;j<6;j++) lines.push(j+' decals: 0 permanent, '+j+' dynamic');
        if (i===2) for (const x of [2184,2256,2328]) for (const y of [4796,4868])
            lines.push('BSP_DECAL index=0 entity=0 position='+x+'.0,'+y+'.0,447.0 material=decals/bloodstain_002 surface=concrete/concrete_floor_02 face=2821 vertices=4 cached=1 alpha=255 batch=1 draw=1 format=524293');
        const n=i===2?6:0;
        if (i<4) lines.push(n+' decals: 0 permanent, '+n+' dynamic');
        lines.push('setpos 2280 4696 526;setang 26 100 0',"Wrote 'screenshots/density_abcd_"+name+'_'+shot+".jpg': ok");
    }
    return [...lines,'DENSITY_END_'+name].join('\n');
}
const cycle=[visit('initial'),'Map: c1m1_hotel','DENSITY_HOTEL',visit('return'),'DENSITY_DONE_cycle'].join('\n');
const check=log=>inspectPass(log,stdout,'','0','cycle');
test('counts live props and six independent, visible, clipped decals on each visit',()=>{
    assert.equal(check(cycle).length,2);
    assert.equal(inspectPass(visit('restart')+'\nDENSITY_DONE_restart',stdout,'','0','restart').length,1);
});
test('rejects stale props, skipped visits, wrong surfaces, camera drift and failed renderer shutdown',()=>{
    for (const [key,replacement] of [['DENSITY_CARTS 24','DENSITY_CARTS 23'],['DENSITY_CARTS 0','DENSITY_CARTS 24'],
        ['Map: c1m1_hotel',''],['format=524293','format=0'],['2184.0','2256.0'],['cached=1','cached=0'],
        ['6 dynamic','5 dynamic'],['setpos 2280','setpos 2301'],['initial_marked','initial_empty'],['DENSITY_DONE_cycle','']]) {
        assert(cycle.includes(key));
        assert.throws(()=>check(cycle.replace(key,replacement)));
    }
    assert.throws(()=>inspectPass(cycle,stdout,'DXGI_ERROR_DEVICE_REMOVED','0','cycle'));
    assert.throws(()=>inspectPass(cycle,stdout,'','1','cycle'));
    assert.throws(()=>inspectPass(cycle,stdout.split('\n')[0],'','0','cycle'));
});
test('pixel gates reject invisible marks, missing model coverage and residual decals',()=>{
    const blank=Buffer.alloc(320*180*3);
    const models=Buffer.from(blank);
    models.fill(64,320*3*25,320*3*31);
    const marked=Buffer.from(models);
    marked.fill(128,320*3*76,320*3*128);
    const frames=Object.fromEntries(Object.entries({empty:blank,dense:models,marked,clear:models,removed:blank})
        .map(([k,b])=>['initial_'+k,b.toString('base64')]));
    assert.equal(compare(frames,'initial').marks.recovered,200*52);
    const partial=Buffer.from(marked);
    partial.fill(0,320*3*116,320*3*124);
    assert.throws(()=>compare({...frames,initial_marked:partial.toString('base64')},'initial'),/missing visible stain/);
    for (const [to,from] of [['marked','dense'],['empty','dense'],['clear','marked']])
        assert.throws(()=>compare({...frames,['initial_'+to]:frames['initial_'+from]},'initial'));
});

test('native shutdown reports failures and rejects dropped batches',()=>{
    const native='ShaderAPI: connected shaderapidx11.dll\nDX11: device stopped, frames 100, submitted 888, failed 2, distinct failures 1, rejected batches 0.';
    assert.equal(inspectPass(cycle,native,'','0','cycle')[0].processFailures,2);
    assert.throws(()=>inspectPass(cycle,native.replace('batches 0','batches 1'),'','0','cycle'),/rejected batches/);
});
