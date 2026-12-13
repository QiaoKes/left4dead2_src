'use strict';

// Build a local comparison from explicit evidence IDs. No images are copied.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const root = path.resolve(__dirname, '../build/perf');
const ids = process.argv.slice(2);
assert.equal(ids.length, 8, 'Pass the stock ID, six variant IDs, then the restored stock ID');
assert.equal(new Set(ids).size, ids.length, 'Duplicate evidence ID');
const data = {}, closeups = [];
let master, hashes;
for (const [index, id] of ids.entries()) {
    assert.match(id, /^[a-f0-9]{10}$/);
    const dir = 'pbr_world-vis_' + id;
    const read = name => fs.readFileSync(path.join(root, dir, name), 'utf8');
    const args = read('args.txt');
    assert.match(args, /-dx11quality 3 /);
    assert.match(args, /-testfullmip concrete\/concrete_floor_02 /);
    assert.equal(read('exit.txt').trim(), '0');
    const log = read('console.log');
    assert(log.includes('PBR_WORLD_END'));
    hashes ??= read('hashes.csv');
    assert.equal(read('hashes.csv'), hashes, 'Mixed runtime builds');
    for (const shot of ['floor', 'light', 'reload', 'room'])
        assert(fs.statSync(path.join(root, dir, 'pbr_world_' + shot + '.jpg')).size > 0);
    let key = index ? 'restore' : 'stock', size = 512;
    if (index > 0 && index < 7) {
        const m = JSON.parse(read('manifest.json'));
        key = m.variant;
        assert.match(key, /^world-[124]k-(base|pbr)$/);
        assert(args.includes('pbr-' + key + '/pak01'));
        size = Number(key[6]) * 1024;
        master ??= m.texture.masterSha256;
        assert.match(master, /^[a-f0-9]{64}$/);
        assert.equal(m.texture.masterSha256, master);
        assert.deepEqual(m.texture.uvScale, [size / 512, size / 512]);
    } else assert(!args.includes(' -vpk '));
    assert(!data[key], 'Duplicate variant');
    assert(log.includes('DX11_TEXTURE name=concrete/concrete_floor_02 size=' + size + 'x' + size + ' '));
    assert.equal(/DX11_PBR draw=concrete\/concrete_floor_02 .*ibl=1 .*kind=world/.test(log), key.endsWith('-pbr'));
    data[key] = dir;
    if (fs.existsSync(path.join(root, dir, 'pbr_world_close.jpg'))) closeups.push(key);
}
fs.writeFileSync(root+'/courtyard.html', `<!doctype html><html lang="zh"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>街道庭院 · 材质对照</title>
<style>body{max-width:1280px;margin:4vh auto;background:#151818;color:#eee;font:16px system-ui;padding:0 2vw}h1{font-size:24px}select,button{font:inherit;padding:6px 10px;background:#293030;color:white;border:1px solid #666;border-radius:6px}section{display:flex;gap:10px;align-items:center;flex-wrap:wrap}figure{position:relative;margin:16px 0 6px}img{display:block;width:100%}#over{position:absolute;inset:0;clip-path:inset(0 50% 0 0)}i{position:absolute;left:50%;top:0;bottom:0;border-left:2px solid #fc9}input{width:100%;accent-color:#edb870}p{color:#bbc4c4;font-size:14px}</style>
<h1>街道庭院 · 混凝土地面</h1><section>左 <select id="left"></select> 右 <select id="right"></select><button id="swap">左右互换</button><select id="shot"><option value="floor">地面</option><option value="light">切换手电</option><option value="reload">材质重载</option><option value="room">第二视角</option></select></section>
<figure><img id="under"><img id="over"><i></i></figure><input aria-label="分界位置" type="range" value="50">
<p>拖动滑块比较原始截图。DX11 · 1280 × 720 · 固定曝光 · 指定测试纹理保留最高层。角色、HUD 和手电初始状态可能不同。PBR 使用粗糙度 0.68、金属度 0 和地图探针，无额外法线和 ORM。</p>
<script>const data=${JSON.stringify(data)},q=s=>document.querySelector(s),a=q('#left'),b=q('#right'),shot=q('#shot'),range=q('input');
for(const k of ['stock','world-1k-base','world-1k-pbr','world-2k-base','world-2k-pbr','world-4k-base','world-4k-pbr','restore'])for(const sel of [a,b])sel.add(new Option(k==='stock'?'原版':k==='restore'?'卸载恢复':k.slice(6).toUpperCase().replace('-BASE',' 基础色').replace('-PBR',' PBR'),k));
const closeups=${JSON.stringify(closeups)};
if(closeups.length>=2)shot.add(new Option('近景（仅已采集组）','close'));
b.value='world-4k-pbr';
function update(){
    for (const sel of [a,b]) {
        for(const option of sel.options)option.disabled=shot.value==='close'&&!closeups.includes(option.value);
        if(sel.selectedOptions[0].disabled)sel.value=closeups.find(k=>k!==(sel===a?b:a).value)||closeups[0];
    }
    for(const [img,sel] of [['#over',a],['#under',b]])q(img).src=data[sel.value]+'/pbr_world_'+shot.value+'.jpg'
}
a.onchange=b.onchange=shot.onchange=update;q('#swap').onclick=()=>{[a.value,b.value]=[b.value,a.value];update()};range.oninput=()=>{q('#over').style.clipPath='inset(0 '+(100-range.value)+'% 0 0)';q('i').style.left=range.value+'%'};update()</script></html>`);
