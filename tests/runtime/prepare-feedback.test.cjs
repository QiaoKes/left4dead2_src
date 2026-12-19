const {test}=require('node:test');
const assert=require('node:assert/strict');
const fs=require('node:fs');
const path=require('node:path');
const {convert,prepare}=require('../../scripts/prepare-feedback.cjs');
const samples=path.join(__dirname,'../../src/game/client/terror/hud/feedback/gvhbox');
const hit=convert(fs.readFileSync(path.join(samples,'hit1.wav')));
test('bundled GVHBOX round trips through the custom pack importer',t=>{
    const root=fs.mkdtempSync(path.join(require('node:os').tmpdir(),'gvhbox-test-'));
    t.after(()=>fs.rmSync(root,{recursive:true,force:true}));
    const out=path.join(root,'custom1');
    assert.equal(prepare(samples,out),12);
    for(const name of fs.readdirSync(samples))
        assert.deepEqual(fs.readFileSync(path.join(out,name)),fs.readFileSync(path.join(samples,name)));
});
test('PCM16 mono round trip and stereo 48k conversion',()=>{
    assert.deepEqual(convert(hit),hit);
    const stereo=Buffer.alloc(44+(hit.length-44)*2);
    hit.copy(stereo,0,0,44);
    stereo.writeUInt32LE(stereo.length-8,4);
    stereo.writeUInt32LE(stereo.length-44,40);
    for(let i=44;i<hit.length;i+=2)
        for(let ch=0;ch<2;ch++) stereo.writeInt16LE(hit.readInt16LE(i),44+(i-44)*2+2*ch);
    stereo.writeUInt32LE(48000,24);
    stereo.writeUInt16LE(2,22);
    stereo.writeUInt32LE(192000,28);
    stereo.writeUInt16LE(4,32);
    const mono=convert(stereo);
    assert.equal(mono.readUInt32LE(24),44100);
    assert.equal(mono.readUInt16LE(22),1);
    assert.equal(mono.length,44+2*Math.round((hit.length-44)/2*44100/48000));
    assert.throws(()=>convert(hit.subarray(0,50)));
    assert.throws(()=>convert(Buffer.from(hit).fill(0,44)));
});
test('pack requires hit1, rejects gaps and preserves existing files',t=>{
    const root=fs.mkdtempSync(path.join(require('node:os').tmpdir(),'combat-test-'));
    t.after(()=>fs.rmSync(root,{recursive:true,force:true}));
    const out=path.join(root,'custom1');
    assert.throws(()=>prepare(root,out),/hit1/);
    fs.writeFileSync(path.join(root,'hit1.wav'),hit);
    fs.writeFileSync(path.join(root,'hit3.wav'),hit);
    assert.throws(()=>prepare(root,out),/consecutively/);
    fs.writeFileSync(path.join(root,'hit2.wav'),hit);
    fs.writeFileSync(path.join(root,'name.txt'),'自定义测试\n');
    assert.equal(prepare(root,out),3);
    assert.equal(fs.readFileSync(path.join(out,'name.txt'),'utf8'),'自定义测试');
    assert.throws(()=>prepare(root,out),/EEXIST/);
    assert.deepEqual(fs.readFileSync(path.join(out,'hit1.wav')),hit);
});
