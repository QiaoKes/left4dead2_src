// SPDX-License-Identifier: GPL-3.0-only
// Offline conversion for user-authored feedback WAVs. Never run on game startup.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const names = ['hit1','hit2','hit3','hit4','hit5','hit6','hit7','hit8',
    'headhit','kill','headkill','special','specialhead','boss'];
function convert(b) {
    const tag = i => b.toString('latin1',i,i+4);
    const u32 = i => b.readUInt32LE(i);
    assert(tag(0)==='RIFF' && tag(8)==='WAVE' && u32(4)+8===b.length, 'Expected RIFF WAV');
    let fmt, data;
    for (let i=12; i+8<=b.length;) {
        const n=u32(i+4);
        assert(i+8+n<=b.length,'Truncated chunk');
        if(tag(i)==='fmt ') fmt=b.subarray(i+8,i+8+n);
        if(tag(i)==='data') data=b.subarray(i+8,i+8+n);
        i+=8+n+(n&1);
    }
    assert(fmt && fmt.length>=16 && data && fmt.readUInt16LE(0)===1 && fmt.readUInt16LE(14)===16,'Expected PCM16');
    const rate=fmt.readUInt32LE(4), channels=fmt.readUInt16LE(2);
    assert([22050,44100,48000].includes(rate) && [1,2].includes(channels),'Expected mono/stereo 22.05/44.1/48 kHz');
    const n=data.length/(2*channels);
    assert(Number.isInteger(n) && n>0 && n<=4*rate,'Expected up to four seconds');
    const mono=new Float64Array(n);
    for(let i=0;i<n;i++) for(let c=0;c<channels;c++)
        mono[i]+=data.readInt16LE(2*(i*channels+c))/channels;
    const frames=Math.round(n*44100/rate);
    const out=Buffer.alloc(44+2*frames);
    out.write('RIFF'); out.writeUInt32LE(out.length-8,4); out.write('WAVEfmt ',8);
    out.writeUInt32LE(16,16); out.writeUInt16LE(1,20); out.writeUInt16LE(1,22);
    out.writeUInt32LE(44100,24); out.writeUInt32LE(88200,28);
    out.writeUInt16LE(2,32); out.writeUInt16LE(16,34);
    out.write('data',36); out.writeUInt32LE(frames*2,40);
    const cutoff=Math.min(1,44100/rate);
    let peak=0;
    for(let i=0;i<frames;i++){
        const x=i*rate/44100;
        let sample=0,weight=0;
        if(rate===44100) sample=mono[i];
        else {
            // Windowed sinc, normalized at both file boundaries.
            for(let j=Math.max(0,Math.ceil(x-24));j<=Math.min(n-1,x+24);j++){
                const a=Math.PI*(x-j), t=a*cutoff;
                const w=(t===0?1:Math.sin(t)/t)*(1+Math.cos(a/24));
                sample+=mono[j]*w;
                weight+=w;
            }
            sample/=weight;
        }
        peak=Math.max(peak,Math.abs(sample));
        out.writeInt16LE(Math.max(-32768,Math.min(32767,Math.round(sample))),44+2*i);
    }
    assert(peak>=1,'Silent after mono downmix');
    return out;
}
function prepare(src,dst) {
    const files=new Map();
    for(const key of names){
        const name=key+'.wav', file=path.join(src,name);
        if(!fs.existsSync(file)) continue;
        assert(fs.statSync(file).size<=1048576,name+' exceeds 1 MiB');
        try { files.set(name,convert(fs.readFileSync(file))); }
        catch(e){ throw Error(name+': '+e.message); }
    }
    assert(files.has('hit1.wav'),'Missing hit1.wav');
    for(let i=2;i<=8;i++) if(files.has('hit'+i+'.wav'))
        assert(files.has('hit'+(i-1)+'.wav'),'Number hit variants consecutively');
    const labelPath=path.join(src,'name.txt');
    let label='';
    if(fs.existsSync(labelPath)){
        assert(fs.statSync(labelPath).size<=128,'name.txt too large');
        label=new TextDecoder('utf-8',{fatal:true}).decode(fs.readFileSync(labelPath)).trim();
        assert(label && !/^[#]|[\x00-\x1f]/.test(label) && Buffer.byteLength(label)<=60,'Invalid name.txt');
    }
    const licenses=new Map();
    for(const name of ['LICENSE.txt','GVHBOX-MIT.txt']){
        const file=path.join(src,name);
        if(!fs.existsSync(file)) continue;
        assert(fs.statSync(file).size<=1048576,'License exceeds 1 MiB');
        licenses.set(name,fs.readFileSync(file));
    }
    fs.mkdirSync(dst);
    for(const [name,text] of licenses) fs.writeFileSync(path.join(dst,name),text,{flag:'wx'});
    if(label) fs.writeFileSync(path.join(dst,'name.txt'),label,{flag:'wx'});
    for(const [name,wav] of files) fs.writeFileSync(path.join(dst,name),wav,{flag:'wx'});
    return files.size;
}
if(require.main===module){
    const [src,dst]=process.argv.slice(2);
    assert(src && dst,'Usage: node scripts/prepare-feedback.cjs SOURCE NEW_DIRECTORY');
    console.log('Prepared WAVs:',prepare(src,dst));
}
module.exports={prepare,convert};
