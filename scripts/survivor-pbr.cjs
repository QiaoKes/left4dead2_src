'use strict';

// Offline opt-in pilot. Only the four reviewed opaque body materials. Keep
// head ramps, eyes, hair, bile variants and infected out of this fixture.
const assert=require('node:assert/strict');
const fs=require('node:fs');
const path=require('node:path');
const {stock}=require('./c1-materials.cjs');
const {build,sourceDigest}=require('./import-pbr.cjs');
const reviewed=[
    ['coach','body','body_color','c65d29ca','520f5aba','5469493a'],
    ['gambler','body','body','e3beaabc','a0df6aae','3fe275df'],
    ['mechanic','body_color','body_color','5fd64366','8e31a648','c9e0283a'],
    ['producer','body','body_color','54e50a89','96286d18','a80527a7']
];
function mapping() {
    return reviewed.map(([actor,vmt,color,...crc])=>{
        const prefix='models/survivors/'+actor+'/'+actor+'_';
        const material=prefix+vmt;
        const dependencies=[material+'.vmt',prefix+color+'.vtf',prefix+'body_normal.vtf'].map((file,i)=>({
            path:'materials/'+file,source:(actor==='gambler'&&i===1?'update':'left4dead2')+'/pak01_dir.vpk',crc:crc[i]
        }));
        return {material,dependencies,fields:{original_albedo:1,roughness:0.72}};
    });
}

function verifySources(materials,index) {
    for (const {dependencies} of materials) for (const {path:file,source,crc} of dependencies) {
        const entry=index.get(file);
        assert(entry && entry.source===source && entry.crc===crc,'Unexpected stock source: '+file);
    }
}

function prepare(run) {
    assert(/^[a-z0-9][a-z0-9-]{0,35}$/.test(run||''),'Expected a new run name');
    const materials=mapping();
    verifySources(materials,stock(new Set(materials.flatMap(row=>row.dependencies.map(d=>d.path)))));
    const root=path.resolve(__dirname,'../build/perf/survivor-pbr-'+run);
    fs.mkdirSync(root);
    const stage=path.join(root,'staging');
    const report=build(root,{revision:'survivor-body-v1',materials},stage);
    assert.deepEqual(report.skipped,[]);
    assert.equal(report.imported.length,materials.length);
    fs.renameSync(stage,path.join(root,'local'));
    console.log(root);
}

function evidence(text,bc5=false) {
    const allowed=new Map(mapping().map(r=>[r.material,sourceDigest(r.material,r.dependencies)]));
    const selected=new Set(),drawn=new Set(),passes=new Set();
    for (const line of text.split(/\r?\n/)) {
        if (/^(DX11_PBR fallback=|DX11: cannot upload texture)/.test(line) || (!bc5 && line.startsWith('PBR_DDS '))) assert.fail(line);
        if (line.startsWith('PBR_PACK material=')) {
            const match=/^PBR_PACK material=(\S+) root=.+[\\/]local digest=(crc32:[\da-f]{8})$/.exec(line);
            assert(match && allowed.get(match[1])===match[2],line);
            selected.add(match[1]);
        }
        if (line.startsWith('DX11_PBR draw=')) {
            const match=/^DX11_PBR draw=(\S+) roughness=0\.720 metallic=0\.000 normal=([01]) orm=0 ibl=[01] .*bc5=\2 roughness_map=0 kind=model$/.exec(line);
            assert(match && selected.has(match[1]) && +match[2]===+bc5,line);
            drawn.add(match[1]);
        }
        if (line.startsWith('DX11_PBR skinned=')) {
            const match=/^DX11_PBR skinned=(\S+) projector=([01]) instance_palette=[01] normal=([01]) ibl=([01])$/.exec(line);
            assert(match && drawn.has(match[1]) && +match[3]===+bc5 && !(match[2]==='1' && match[4]==='1'),line);
            passes.add(match[2]);
        }
    }
    assert(drawn.size>=3,'Expected at least three visible survivors');
    assert.equal(passes.size,2,'Expected skinned base and projector draws');
    return {selected:[...selected],drawn:[...drawn],passes:[...passes]};
}
if (require.main===module) {
    if (process.argv[2]==='--check') console.log(JSON.stringify(evidence(fs.readFileSync(process.argv[3],'utf8'))));
    else prepare(process.argv[2]);
}
module.exports={mapping,verifySources,evidence};
