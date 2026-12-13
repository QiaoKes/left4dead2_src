'use strict';

// Explicit local test overlays only. Never modify a mounted VPK or ship a VMT.
const fs=require('node:fs');
const path=require('node:path');
const assert=require('node:assert/strict');
const {execFileSync}=require('node:child_process');
const {createHash}=require('node:crypto');
const {crc32}=require('node:zlib');
const {indexVpk}=require('./world-pbr.cjs');
const {stock}=require('./c1-materials.cjs');
const repo=path.resolve(__dirname,'..'), perf=path.join(repo,'build/perf');
const source='left4dead2/pak01_dir.vpk';
const vmt='materials/particle/smoke1/smoke1.vmt',vtf=vmt.slice(0,-3)+'vtf';
const sha=data=>createHash('sha256').update(data).digest('hex');

function variant(data,distance) {
    assert([12,24].includes(distance),'Expected 12 or 24');
    assert.equal(crc32(data),0xf53b4a1a,'Unreviewed smoke VMT');
    const text=data.toString('ascii');
    assert.equal(text.match(/^\$depthblend 0\r?$/gm)?.length,1);
    return Buffer.from(text.replace('$depthblend 0',() => '$depthblend 1\r\n$depthblendscale '+distance),'ascii');
}

function inputs() {
    const entries=stock(new Set([vmt,vtf]));
    for (const [key,crc] of [[vmt,'f53b4a1a'],[vtf,'d6b3affb']]) {
        const row=entries.get(key);
        assert(row && row.source===source && row.crc===crc,'Changed smoke source: '+key);
    }
    const index=new Map();
    indexVpk(path.join(repo,'build/windows/x64/release/game',source),new Set([vmt]),index);
    return index.get(vmt).data;
}

function check(file,data,distance) {
    const index=new Map();
    indexVpk(file,{has:key=>{assert.equal(key,vmt);assert(!index.has(key));return true;}},index);
    assert.equal(index.size,1);
    assert.deepEqual(index.get(vmt).data,variant(data,distance));
    return sha(fs.readFileSync(file));
}

function main(verify) {
    const data=inputs();
    assert.equal(fs.realpathSync(perf),perf);
    for (const distance of [12,24]) {
        const name='smoke-fade-'+distance,root=path.join(perf,'fixtures',name);
        const target=path.join(root,'pak01_dir.vpk');
        if (!verify && !fs.existsSync(target)) {
            const stage=fs.mkdtempSync(path.join(perf,'smoke-fade-'));
            try {
                fs.mkdirSync(path.dirname(path.join(stage,vmt)),{recursive:true});
                fs.writeFileSync(path.join(stage,vmt),variant(data,distance),{flag:'wx'});
                execFileSync('pwsh',['-NoProfile','-File',path.join(repo,'tests/runtime/new-fixture-vpk.ps1'),
                    '-Name',name,'-Source',stage]);
            } finally {fs.rmSync(stage,{recursive:true,force:true});}
        }
        assert.equal(fs.realpathSync(root),root);
        console.log(name,check(target,data,distance));
    }
}
if (require.main===module) {
    assert(process.argv.length===2 || (process.argv.length===3 && process.argv[2]==='--verify'));
    main(process.argv[2]==='--verify');
}
module.exports={variant,inputs,check};
