'use strict';
const { test } = require('node:test');
const assert = require('node:assert/strict');
const {summarize} = require('../../scripts/c1-stability.cjs');

const stdout = 'ShaderAPI: connected shaderapidx11.dll\nDX11: static uploads 700 bytes, stream cache hits 20';
const sample = mib => 'DX11: 300 Present intervals p50=7 p99=11 ms, local VRAM='+mib+' MiB (-1 unavailable)';
const log = [...['c1m1_hotel','c1m2_streets','c1m3_mall','c1m4_atrium'].flatMap((name,i)=>[
    'Map: '+name,sample(i===1 ? -1 : 201+i),'C1_'+name,"Wrote 'screenshots/test.jpg': ok",sample(220+i),
    '---- Host_Changelevel ----',sample(999)
]),'C1_QUICK_END'].join('\n');

test('VRAM snapshots ignore loading gaps and preserve unavailable values',()=>{
    const result = summarize(log,stdout,'running out of space: block size 16','0',false);
    assert.deepEqual(result.visits.map(v=>v.checkpointMiB),[201,null,203,204]);
    assert.deepEqual(result.visits.map(v=>v.peakMiB),[220,221,222,223]);
    assert.equal(result.sameStageDeltaMiB,null);
    assert.equal(result.warnings.space.count,1);
});

test('rejects partial visits, device loss, abnormal exits and incomplete shutdown',()=>{
    for (const args of [[log.replace('C1_QUICK_END',''),stdout,'','0'],
        [log.replace('Wrote','Missing'),stdout,'','0'],[log,stdout,'DXGI_ERROR_DEVICE_REMOVED','0'],
        [log,stdout,'','1'],[log,stdout.split('\n')[0],'','0']]) {
        assert.throws(()=>summarize(...args,false));
    }
});

test('a normal client exit does not hide rejected StudioRender geometry',()=>{
    for (const error of ['Unable to apply decals to model', 'Unable to allocate decal mesh slots',
        'Unable to project decal vertices', 'Unable to append decal geometry', 'Invalid decal mesh vertex count']) {
        assert.throws(()=>summarize(log,stdout,error+' on example.mdl','0',false),/dropped a model decal/);
    }
});
