'use strict';

const fs=require('node:fs');
const path=require('node:path');
const assert=require('node:assert/strict');
const {createHash}=require('node:crypto');
const {execFileSync}=require('node:child_process');
const {stock}=require('./c1-materials.cjs');
const {indexVpk}=require('./world-pbr.cjs');
const {mapping,verifySources,evidence}=require('./survivor-pbr.cjs');
const {build,layout,sourceDigest}=require('./import-pbr.cjs');
const {inspect}=require('./remix-evidence.cjs');
const sha=bytes=>createHash('sha256').update(bytes).digest('hex');
const manifestHash='587329664284e699e35a3ced0159941711531743398f1ee510219fbaac3c24d1';

function validatePack(root) {
    const read=file=>fs.readFileSync(path.join(root,file));
    const kv=read('materials.kv');
    assert.equal(sha(kv),manifestHash,'Unexpected survivor BC5 manifest');
    const files=[...kv.toString().matchAll(/"normal" "([a-f0-9]{64}\.dds)"/g)].map(m=>m[1]);
    assert.equal(new Set(files).size,4);
    const {revision,imported,skipped}=JSON.parse(read('report.json'));
    assert.equal(revision,'survivor-body-bc5-v1');
    assert.deepEqual(skipped,[]);
    const reviewed=mapping();
    assert.equal(imported.length,reviewed.length);
    for (const [i,{material,dependencies,fields}] of reviewed.entries()) {
        const row=imported[i];
        assert.equal(row.material,material);
        assert.deepEqual(row.dependencies,dependencies);
        assert.deepEqual(row.values,{source_digest:sourceDigest(material,dependencies),...fields,normal:files[i]});
        const info=layout(read(files[i]),'normal');
        assert.deepEqual([info.width,info.height,info.levels,info.format,info.sha256+'.dds'],[2048,2048,12,83,files[i]]);
    }
    return imported;
}

function verifyUploads(root,text) {
    const rows=validatePack(root);
    const expected=new Set(rows.map(r=>r.values.normal));
    for (const line of text.split(/\r?\n/)) {
        if (!line.startsWith('PBR_DDS ')) continue;
        const upload=/^PBR_DDS name=__dds\/1\/[a-f0-9]{32} size=2048x2048 levels=12 file=(.+)$/.exec(line);
        assert(upload && expected.has(path.basename(upload[1])) &&
            path.resolve(path.dirname(upload[1])).toLowerCase()===path.resolve(root).toLowerCase(),line);
    }
    const report=inspect(text,root,rows,name=>fs.readFileSync(path.join(root,name)));
    assert.equal(report.uploads,4);
    assert.equal(report.selected,4);
    assert(report.drawn>=3);
    return report.uploads;
}

function prepare(run,python) {
    assert(/^[a-z0-9][a-z0-9-]{0,35}$/.test(run||'') && python,'Expected a new run name and Python executable');
    const materials=mapping();
    verifySources(materials,stock(new Set(materials.flatMap(row=>row.dependencies.map(d=>d.path)))));
    const perf=path.resolve(__dirname,'../build/perf');
    assert.equal(fs.realpathSync(perf),perf);
    const root=path.join(perf,'survivor-pbr-'+run);
    const selected=new Map(),normals=[];
    indexVpk(path.resolve(perf,'../windows/x64/release/game/left4dead2/pak01_dir.vpk'),
        new Set(materials.map(r=>r.dependencies[2].path)),selected);
    fs.mkdirSync(root);
    for (const row of materials) {
        const {path:file,crc}=row.dependencies[2],input=selected.get(file).data;
        const audit=JSON.parse(execFileSync(python,[path.join(__dirname,'survivor-normal.py'),run,crc],{input}));
        assert.equal(sha(input),audit.inputSha256);
        row.fields.normal=crc+'.dds';
        const info=layout(fs.readFileSync(path.join(root,row.fields.normal)),'normal');
        assert.deepEqual([info.width,info.height,info.levels,info.format,info.sha256],[2048,2048,12,83,audit.sha256]);
        assert(audit.rmsDegrees.length===12 && audit.rmsDegrees.every(d=>d>=0 && d<=2));
        normals.push({file,...audit});
    }
    const stage=path.join(root,'staging');
    const report=build(root,{revision:'survivor-body-bc5-v1',materials},stage);
    assert.deepEqual(report.skipped,[]);
    assert.equal(report.imported.length,materials.length);
    const manifest=sha(fs.readFileSync(path.join(stage,'materials.kv')));
    validatePack(stage);
    fs.writeFileSync(path.join(root,'audit.json'),JSON.stringify({manifest,normals},null,2)+'\n',{flag:'wx'});
    fs.renameSync(stage,path.join(root,'local'));
    console.log(root,manifest,Math.max(...normals.flatMap(row=>row.rmsDegrees)));
}
if (require.main===module) {
    if (process.argv[2]==='--verify') validatePack(process.argv[3]);
    else if (process.argv[2]==='--check') {
        const text=fs.readFileSync(process.argv[4],'utf8');
        const uploads=verifyUploads(process.argv[3],text);
        console.log(JSON.stringify({...evidence(text,true),uploads}));
    }
    else prepare(...process.argv.slice(2));
}
module.exports={validatePack,verifyUploads};
