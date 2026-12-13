'use strict';
// Re-read the original logs and hash lists. A cached route.json cannot prove a draw.
const assert=require('node:assert/strict');
const fs=require('node:fs');
const path=require('node:path');
const {createHash}=require('node:crypto');
const {archive}=require('./c1-preview-audit.cjs');
const {cameras,recorded,plan,evidence,stockEvidence}=require('./c1-tile-route.cjs');
const read=f=>fs.readFileSync(f,'utf8');
const normal=['mall_hall','atrium_top_east','atrium_pour'];
const narrow=['mall_corner','atrium_shop','atrium_storefront'];
const notes={
    mall_hall:'看扶梯左侧地砖缝线、反光和颗粒。',
    atrium_top_east:'看上层走道的斜视地砖与亮暗交界。',
    atrium_pour:'看加油口左侧，避开展车与动态提示。',
    mall_corner:'门框和柱子可能挡住窄面。关联 2775_-2876_-71。',
    atrium_shop:'唯一候选面在围网后。关联 -2251_-4853_608。',
    atrium_storefront:'木板和提示可能遮挡窄面。关联 -4989_-4432_336。'
};

function validateRun(log,stdout,id,shots) {
    assert.match(stdout,/^DX11: quality=3 pbr=1 ibl=1 gtao=1 ssgi=1 ssr=1 smaa=2$/m);
    const aa=log.match(/^DX11_SMAA .+$/gm);
    assert(aa?.every(x=>x==='DX11_SMAA mode=2 size=1280x720 passes=3'),'Unexpected SMAA output');
    const written=[...log.matchAll(/^Wrote 'screenshots\/(tile_\w+)\.jpg': .*?\((\d+x\d+)\)/gm)];
    assert.deepEqual(written.map(m=>[m[1],m[2]]),shots.map(s=>[id+'_'+s.id,'1280x720']),'Missing, reordered or resized screenshot');
    const poses=[...log.matchAll(/^setpos (.+);setang (.+)$/gm)].map(m=>(m[1]+' '+m[2]).trim().split(/\s+/).map(Number));
    assert.equal(poses.length,shots.length,'Extra or missing camera samples');
    return poses;
}

function validatePair(a,b,report) {
    assert.equal(a.scenario,b.scenario,'Different scenarios');
    assert.equal(a.command,b.command,'Different launch flags');
    assert.equal(a.poses.length,20);
    assert.equal(b.poses.length,20);
    a.poses.forEach((pose,i)=>{
        assert.equal(pose.length,6);
        assert.equal(b.poses[i].length,6);
        pose.forEach((v,k)=>{
            const delta=v-b.poses[i][k];
            assert(Math.abs(k<3?delta:delta-360*Math.round(delta/360))<=.01,'Different camera '+i+' axis '+k);
        });
    });
    assert.equal(report.verified,24);
    assert.equal(report.drawn,24);
    assert.equal(report.rows.length,24);
    assert.equal(new Set(report.rows.map(r=>r.material)).size,24);
    assert(report.rows.every(r=>r.status==='drawn' && r.ibl.includes(1)),'Missing tile draw with IBL');
}

function compare(enhanced,stock) {
    const base=path.dirname(enhanced);
    assert.equal(path.dirname(stock),base,'Different installations');
    const roots=['Game Root','游戏 Game Root'].map(n=>path.join(base,n)).filter(fs.existsSync);
    assert.equal(roots.length,1);
    const root=roots[0],local=path.join(root,'enhanced/packs/local');
    assert.deepEqual(fs.readdirSync(path.join(root,'empty-packs')),[]);
    const files=[path.join(base,'runtime.zip'),path.join(local,'materials.kv'),path.join(local,'report.json')];
    const zip=createHash('sha256').update(fs.readFileSync(files[0])).digest('hex');
    assert.equal(zip,read(files[0]+'.sha256').trim().toLowerCase(),'Changed ZIP');
    const load=(dir,empty)=>{
        const id=path.basename(dir);
        assert(/^tile_[0-9a-f]{10}$/.test(id));
        const {log,stdout,count}=archive(dir,files);
        assert.equal(count,20);
        const scenario=recorded(path.join(dir,'console.log')).replaceAll('\r','').trimEnd();
        const shots=cameras(scenario);
        const args=read(path.join(dir,'args.txt')).trim();
        const packs=[...args.matchAll(/-pbrpackroot "([^"]+)"/g)];
        assert.equal(packs.length,1);
        assert.equal(path.resolve(packs[0][1]),path.join(root,empty?'empty-packs':'enhanced/packs'));
        assert(args.includes('-testscript '+id+'.txt '));
        const command=args.replace(packs[0][0],'PACK').replace(id+'.txt','SCENE');
        const poses=validateRun(log,stdout,id,shots);
        return {id,log,scenario,shots,poses,command};
    };
    const a=load(enhanced,false),b=load(stock,true);
    stockEvidence(b.log,b.shots);
    const report=evidence(local,a.log,a.shots,plan(a.shots));
    validatePair(a,b,report);
    const ids=a.shots.map(s=>s.id);
    for (const id of [...normal,...narrow]) assert(ids.includes(id));
    return {enhanced:a.id,stock:b.id,zip,verified:report.verified,drawn:report.drawn,
        normal,narrow,other:ids.filter(id=>!normal.includes(id)&&!narrow.includes(id)),
        views:a.shots.map(({id,map},i)=>({id,map,enhanced:a.poses[i],stock:b.poses[i]}))};
}

function page(result) {
    const groups=[['普通地砖',result.normal],['窄面与遮挡',result.narrow],['其余机位',result.other]];
    const options=groups.map(([label,ids])=>'<optgroup label="'+label+'">'+ids.map(id=>'<option>'+id+'</option>').join('')+'</optgroup>').join('');
    return `<!doctype html><html lang="zh-CN"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>C1 地砖同机位对照</title><style>
*{box-sizing:border-box}body{margin:0;background:#141918;color:#f1f4ec;font:16px/1.55 system-ui,sans-serif}
main{width:min(96%,1280px);margin:3vh auto}header,footer,nav{display:flex;align-items:center;justify-content:space-between;gap:10px;flex-wrap:wrap}
h1{font-size:clamp(22px,3vw,34px);margin:0}small,footer{color:#bac9c1}select,button,a{color:inherit;font:inherit}
button,select{background:#24312f;border:1px solid #62786c;border-radius:5px;padding:7px 12px;cursor:pointer}
figure{aspect-ratio:16/9;position:relative;margin:10px 0;--x:50%;background:#090c0a}
img{width:100%;position:absolute;inset:0}#before{clip-path:inset(0 calc(100% - var(--x)) 0 0)}
#bar{position:absolute;left:var(--x);height:100%;border-left:2px solid #cefa85}input{width:100%;accent-color:#cefa85;cursor:ew-resize}
#note{color:#d2eea8;margin:14px 0 4px}footer{font-size:14px}a{padding:6px 0}small{overflow-wrap:anywhere}
</style><main><header><h1>C1 地砖同机位对照</h1><nav><button id="prev" aria-label="上一张">←</button><select id="view" aria-label="机位">${options}</select><button id="next" aria-label="下一张">→</button></nav></header>
<p id="note"></p><small id="pose"></small>
<figure id="stage"><img id="after" alt="增强材质"><img id="before" alt="空包原版材质"><div id="bar"></div></figure>
<input id="cut" aria-label="左右对照分界线" type="range" value="50">
<footer><a id="left" target="_blank">左侧 · 空包原图</a><span>拖动分界线。动态提示、动作与曝光可能变化。</span><a id="right" target="_blank">右侧 · 增强原图</a></footer>
<p>24 项地砖在本次会话有绘制记录。窄面可能被围网、门框或木板遮挡，须逐图复核可见范围。</p>
<small>DX11 档 3 · SMAA Ultra · 1280 × 720 · ZIP ${result.zip}<br>空包 ${result.stock} · 增强 ${result.enhanced}</small>
<script>
const el=id=>document.getElementById(id),s=el('view'),notes=${JSON.stringify(notes)},data=${JSON.stringify(result)};
function show(){
 const v=data.views.find(x=>x.id===s.value);
 el('left').href=el('before').src=data.stock+'/'+s.value+'.jpg';
 el('right').href=el('after').src=data.enhanced+'/'+s.value+'.jpg';
 el('note').textContent=notes[s.value]||'核对地砖接缝、反光和接触边缘。';
 el('pose').textContent=v.map+' · 眼位和角度 '+v.enhanced.map(x=>x.toFixed(2)).join(' / ');
}
function step(d){s.selectedIndex=(s.selectedIndex+d+s.length)%s.length;show()}
el('prev').onclick=()=>step(-1);el('next').onclick=()=>step(1);s.onchange=show;
el('cut').oninput=e=>el('stage').style.setProperty('--x',e.target.value+'%');show();
</script></main></html>`;
}

if (require.main===module) {
    assert.equal(process.argv.length,4,'Expected enhanced and stock tile directories');
    const dirs=process.argv.slice(2).map(d=>fs.realpathSync(d));
    const result=compare(...dirs);
    const output=path.join(path.dirname(dirs[0]),'Compare-'+result.enhanced+'-'+result.stock);
    fs.writeFileSync(output+'.html',page(result));
    fs.writeFileSync(output+'.json',JSON.stringify(result,null,2)+'\n');
    console.log(output+'.html');
}
module.exports={compare,validateRun,validatePair,page};
