'use strict';
const test=require('node:test');
const assert=require('node:assert/strict');
const fs=require('node:fs');
const path=require('node:path');
const {variant,inputs,check}=require('../../scripts/smoke-fade.cjs');
const perf=path.resolve(__dirname,'../../build/perf');
const staged=fs.existsSync(path.join(perf,'../windows/x64/release/game/left4dead2/pak01_dir.vpk'));

test('smoke fixture refuses unknown material data and other fade distances',()=>{
    for (const value of [0,1,12,24,50,'12']) assert.throws(()=>variant(Buffer.from('$depthblend 0'),value));
});

test('smoke samples change only depth blending and its scale',
    {skip:!staged && 'Requires isolated stock VPKs'},()=>{
    const data=inputs();
    for (const distance of [12,24]) {
        const overlay=variant(data,distance).toString('ascii');
        assert.equal(overlay.replace('$depthblend 1\r\n$depthblendscale '+distance,'$depthblend 0'),data.toString('ascii'));
    }
    assert.throws(()=>variant(data,50));
});

test('each reviewed package contains exactly one VMT matching the requested scale',
    {skip:!staged || !fs.existsSync(path.join(perf,'fixtures/smoke-fade-24/pak01_dir.vpk'))},()=>{
    const data=inputs();
    for (const distance of [12,24]) {
        const file=path.join(perf,'fixtures/smoke-fade-'+distance,'pak01_dir.vpk');
        assert.match(check(file,data,distance),/^[0-9a-f]{64}$/);
        assert.throws(()=>check(file,data,36-distance));
    }
});
