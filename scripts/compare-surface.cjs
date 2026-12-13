'use strict';
// Local comparison only. Do not embed screenshots or require a web server.
const fs = require('node:fs'), path = require('node:path'), assert = require('node:assert/strict');
const root = path.resolve(__dirname,'../build/perf');
const ids = process.argv.slice(2);
const dds = ids[0] === '--dds';
if (dds) ids.shift();
const labels = dds ? ['原版','VTF 完整试包','DDS · ORM','DDS · BC4'] :
    ['原版','AI 2K 主色','主色 + Detail','完整 PBR + Detail'];
assert(ids.length===6 || (dds && ids.length===7),
    'Pass four fixed views and two motion IDs. DDS optionally accepts a seventh half-detail capture.');
if (ids.length===7) labels.push('DDS · BC4 · 半强度 Detail');
assert.equal(new Set(ids).size,ids.length);
let binaries;
for (const [i,id] of ids.entries()) {
    const moving=i===4 || i===5;
    assert.match(id,/^[a-f0-9]{10}$/);
    const read = name => fs.readFileSync(path.join(root,'pbr_world-vis_'+id,name),'utf8');
    const log=read('console.log'), args=read('args.txt'), hashes=read('hashes.csv');
    assert.equal(read('exit.txt').trim(),'0');
    assert.equal(hashes,binaries ??= hashes);
    assert.match(args,/-dx11quality 3\b/);
    assert.match(read('game.log'),/ShaderAPI: connected shaderapidx11.dll/);
    assert.match(log,/PBR_WORLD_END/);
    assert.equal(args.includes('-localbaseline'),dds ? i!==1 : i===0 || i===4);
    assert.equal(args.includes('-testfullmip'),!moving);
    if (dds && !moving) {
        const poses=Array.from(log.matchAll(/^setpos (.+);setang (.+)$/gm),m=>
            (m[1]+' '+m[2]).trim().split(/\s+/).map(Number)).slice(0,2).flat();
        assert.equal(poses.length,12);
        [2300,4760,526,37,115,0,2300,4760,464,78,115,0].forEach((v,j)=>
            assert(Math.abs(v-poses[j])<=0.01,'Unsettled camera: '+id));
    }
    assert.equal(/DX11_DETAIL material=concrete\/concrete_floor_02 .*linear=1/.test(log),
        (dds ? [1,2,3,5,6] : [2,3,5]).includes(i));
    const draw=log.split(/\r?\n/).find(line=>line.includes('DX11_PBR draw=concrete/concrete_floor_02 '));
    if (dds && [2,3,5,6].includes(i)) {
        assert.match(args,/-pbrpackroot /);
        assert.match(log,/PBR_DDS .*size=2048x2048 levels=12 /);
        assert.doesNotMatch(log,/DX11: cannot upload texture/);
        assert.match(draw,i===2 ? /normal=1 orm=1 ibl=1 .*bc5=1 roughness_map=0 kind=world/ :
            /normal=1 orm=0 ibl=1 .*bc5=1 roughness_map=1 kind=world/);
        assert.match(log,i===6 ? /DX11_DETAIL material=concrete\/concrete_floor_02 .*factor=0\.360 / :
            /DX11_DETAIL material=concrete\/concrete_floor_02 .*factor=0\.720 /);
        if (!moving) assert.equal((log.match(/PBR_PACK material=concrete\/concrete_floor_02 .* digest=/g)||[]).length,2);
    } else if (dds ? i===1 : i===3 || i===5) {
        assert.match(draw,/normal=1 orm=1 ibl=1 .*kind=world/);
    } else assert.equal(draw,undefined);
    const shots=!moving ? ['floor','light','close','reload','room'] : Array.from({length:32},(_,j)=>'move_'+String(j).padStart(2,'0'));
    for(const shot of shots) assert(fs.statSync(path.join(root,'pbr_world-vis_'+id,'pbr_world_'+shot+'.jpg')).size>1000);
}
const page=`<!doctype html><html lang="zh"><meta charset="utf-8"><title>街道庭院 · 材质逐层对照</title>
<style>body{margin:3vh auto;width:min(96%,1280px);background:#11181d;color:#eef3f4;font:16px system-ui}select,button{font:inherit;background:#273640;color:white;border:0;padding:8px;border-radius:5px}figure{position:relative;margin:12px 0}img{width:100%;display:block}#a,i{position:absolute;inset:0}i{width:2px;background:#fff}input{accent-color:#66cfcc;width:100%}p{color:#b7cccf}</style>
<h2>街道庭院　·　DX11 画质 3</h2>
<select id="shot"><option value="move">自然曝光 · 接近地面</option><option value="floor">固定曝光 · 普通</option><option value="light">切换手电</option><option value="close">近景</option><option value="reload">材质重载</option><option value="room">室内</option></select>
左 <select id="lhs"></select> 右 <select id="rhs"></select>
<button id="leftOnly">全左</button> <button id="half">对半</button> <button id="rightOnly">全右</button>
<figure><img id="b"><img id="a"><i id="line"></i></figure>
<input type="range" id="split" value="50" aria-label="对比分界">
<div id="motion"><button id="play">播放 / 暂停</button> <span id="count"></span><input type="range" id="frame" min="0" max="31" value="0" aria-label="镜头序号"></div>
<p id="caption"></p><script>
const ids=${JSON.stringify(ids)}, el=id=>document.getElementById(id);
for(const name of ['lhs','rhs']) for(const label of ${JSON.stringify(labels)})el(name).add(new Option(label));
el('rhs').selectedIndex=3;
let timer;
function draw(){
 const moving=el('shot').value==='move', frame=Number(el('frame').value);
 const shot=moving?'move_'+String(frame).padStart(2,'0'):el('shot').value;
 const fixed=[0,1,2,3,6];
 const l=moving?4:fixed[el('lhs').selectedIndex],r=moving?5:fixed[el('rhs').selectedIndex];
 el('motion').hidden=!moving;el('lhs').disabled=el('rhs').disabled=moving;
 const src=i=>'pbr_world-vis_'+ids[i]+'/pbr_world_'+shot+'.jpg';
 el('a').src=src(l);el('b').src=src(r);el('count').textContent=(frame+1)+' / 32';
 el('caption').textContent=ids[l]+'　/　'+ids[r]+'　'+(moving?'正常 mip。两次独立采样，镜头插值略有偏差。只看运动趋势。':'固定主色顶级 mip。只比较地面，手电为切换前后两种状态。');
}
function slide(v){el('split').value=v;el('a').style.clipPath='inset(0 '+(100-v)+'% 0 0)';el('line').style.left=v+'%'}
function stop(){clearInterval(timer);timer=null}
el('shot').onchange=()=>{stop();if(el('shot').value==='move'){el('lhs').selectedIndex=0;el('rhs').selectedIndex=3}draw()};
el('lhs').onchange=el('rhs').onchange=el('frame').oninput=draw;
el('split').oninput=()=>slide(el('split').value);
el('leftOnly').onclick=()=>slide(100);el('half').onclick=()=>slide(50);el('rightOnly').onclick=()=>slide(0);
el('play').onclick=()=>{if(timer)return stop();timer=setInterval(()=>{el('frame').value=(Number(el('frame').value)+1)%32;draw()},125)};
draw();slide(50);
</script></html>`;
fs.writeFileSync(path.join(root,dds?'courtyard-dds.html':'courtyard-surface.html'),page);
