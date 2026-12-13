'use strict';

// Read-only reconciliation. Keep the route camera verdict separate from the
// session draw set, and fail the command on either incomplete coverage or drift.
const fs=require('node:fs');
const path=require('node:path');
const assert=require('node:assert/strict');
const {createHash}=require('node:crypto');
const {audit,match}=require('./c1-materials.cjs');
const {targets:excluded}=require('./remix-props.cjs');
const {cameras,recorded,plan,cameraDrift,tileDraws}=require('./c1-tile-route.cjs');
const {summarize}=require('./c1-stability.cjs');
const maps=['c1m1_hotel','c1m2_streets','c1m3_mall','c1m4_atrium'];
const read=f=>fs.readFileSync(f,'utf8');
const hash=f=>createHash('sha256').update(fs.readFileSync(f)).digest('hex');

function reconcile(quick,route,scenarios) {
    const names=rows=>rows.map(r=>r.material);
    const all=new Set(names(quick.rows));
    assert.equal(all.size,55);
    assert.equal(quick.rows.length,55);
    assert(excluded.every(m=>!all.has(m)));
    assert.deepEqual(scenarios.map(s=>s.name),maps);
    const initial=new Set(names(quick.rows.filter(r=>r.status==='drawn')));
    assert.equal(initial.size,quick.drawn);
    const patch=names(quick.rows).filter(m=>m.startsWith('maps/'));
    assert.equal(patch.length,24);
    assert.deepEqual(names(route.rows).sort(),patch.sort());
    assert(route.rows.every(r=>r.status==='drawn' && r.ibl.includes(1)),'Missing tile draw with IBL');
    const added=patch.filter(m=>!initial.has(m));
    assert.deepEqual([...quick.boundOnly].sort(),added);
    assert.equal(new Set([...initial,...names(route.rows)]).size,55);
    const byMap=scenarios.map(({name,selected,summary})=>{
        const tiles=selected.filter(r=>r.material.startsWith('maps/'));
        assert.deepEqual(names(selected).sort(),[...all].filter(m=>!m.startsWith('maps/')||m.startsWith('maps/'+name+'/')).sort());
        assert(selected.every(r=>r.match));
        assert.equal(summary.eligible,selected.length);
        assert.equal(summary.patchVariants,tiles.length);
        const extra=tiles.filter(r=>added.includes(r.material));
        return {name,eligible:selected.length,worldFaces:summary.faces,directFaces:summary.directFaces,
            directRoots:summary.directRoots,patches:tiles.length,quickPatches:tiles.length-extra.length,
            extraPatches:extra.length,extraPatchFaces:extra.reduce((sum,r)=>sum+r.faces,0)};
    });
    return {selected:all.size,uploads:quick.uploads,quickDraws:initial.size,routeTiles:patch.length,
        overlap:patch.length-added.length,added,union:initial.size+added.length,byMap,excluded};
}

function archive(dir,common) {
    const get=name=>read(path.join(dir,name));
    const files=[...common,path.join(dir,'scenario.txt')];
    const lines=get('hashes.csv').trim().split(/\r?\n/).slice(1);
    assert.equal(lines.length,files.length);
    for (const [i,file] of files.entries()) {
        const row=/^"SHA256","([a-f0-9]{64})","([^"]+)"$/i.exec(lines[i]);
        assert(row && path.resolve(row[2])===file && row[1].toLowerCase()===hash(file),'Changed archive '+file);
    }
    assert.equal(get('exit.txt').trim(),'0');
    const log=get('console.log'),stdout=get('game.log'),stderr=get('game.err');
    assert.match(stdout,/ShaderAPI: connected shaderapidx11\.dll/);
    assert.match(stdout,/DX11: static uploads \d+ bytes, stream cache hits \d+/);
    assert.doesNotMatch(log,/AN ERROR HAS OCCURR?ED|column = \(\d+\) : error |DX11: cannot upload texture|^Unknown command: /m);
    const key=path.basename(dir).replace(/^enhanced-/,'');
    const shots=[...get('scenario.txt').matchAll(/^jpeg (\w+) /gm)].map(m=>m[1]);
    assert.equal(new Set(shots).size,shots.length);
    for (const shot of shots) {
        assert(shot.startsWith(key+'_'));
        assert(fs.statSync(path.join(dir,shot.slice(key.length+1)+'.jpg')).size>0);
    }
    return {log,stdout,stderr,count:shots.length};
}

function inspect(pack,main,route) {
    const base=fs.realpathSync(path.dirname(main));
    assert.equal(fs.realpathSync(path.dirname(route)),base);
    const local=path.join(base,'Game Root/enhanced/packs/local');
    const files=[path.join(base,'runtime.zip'),path.join(local,'materials.kv'),path.join(local,'report.json')];
    const quick=archive(main,files),extra=archive(route,files);
    summarize(quick.log,quick.stdout,quick.stderr,'0',false);
    assert.equal(quick.count,15);
    assert.equal(extra.count,20);
    const key=path.basename(main).replace(/^enhanced-/,'');
    const normalize=text=>text.replaceAll('\r','').trimEnd();
    const archived=read(path.join(main,'scenario.txt')).replaceAll('jpeg '+key+'_','jpeg ');
    assert.equal(normalize(archived),normalize(read(path.resolve(__dirname,'../tests/runtime/c1quick.txt'))));
    const coverage=audit(fs.realpathSync(pack),()=>{});
    assert.deepEqual(coverage.sources,JSON.parse(read(path.join(base,'sources.json'))));
    assert.equal(coverage.manifest,hash(files[1]));
    assert.equal(hash(path.join(pack,'local/report.json')),hash(files[2]));
    const initial=match(local,path.join(main,'console.log'));
    const shots=cameras(recorded(path.join(route,'console.log')));
    const drift=cameraDrift(extra.log,shots);
    const tiles=tileDraws(local,extra.log,plan(shots));
    return {manifest:coverage.manifest,zip:hash(files[0]),worldRoots:coverage.roots.length,
        ...reconcile(initial,tiles,coverage.scenarios),cameras:shots.length,drift,accepted:!drift.length};
}

if (require.main===module) {
    assert.equal(process.argv.length,5,'Usage: node scripts/c1-preview-audit.cjs pack-dir enhanced-run tile-run');
    const report=inspect(...process.argv.slice(2).map(f=>fs.realpathSync(f)));
    console.log(JSON.stringify(report,null,2));
    if (!report.accepted) process.exitCode=1;
}
module.exports={reconcile,inspect,archive};
