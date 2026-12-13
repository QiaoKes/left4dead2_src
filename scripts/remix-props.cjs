'use strict';

// Isolate one input at a time for the four hotel props. Read an already
// verified XY batch, with no conversion or changes to the original pack.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const {createHash} = require('node:crypto');
const {build,sourceDigest} = require('./import-pbr.cjs');
const approved = require('./remix-reviewed.json');
const targets = ['models/props_equipment/sleeping_bag1','models/props_equipment/sleeping_bag2',
    'models/props/cs_office/shelves_metal','models/props_urban/ashtray_stand001'];
const perf = path.resolve(__dirname,'../build/perf');
const shelf = 'models/props/cs_office/shelves_metal';
const variants = new Map([
    ['original',{folder:'props',uploads:8,
        m2:'a66cf5ce015784eab8f0a531a3279f00f5f0202cd9b11b9982e585fb86d77da6'}],
    ['reference',{folder:'reference',uploads:12,
        m2:'4d95b1bfe4f5e172c9de8854f548a5f219799190cad1aac4369dc2a896cde03a'}],
    ['shelf-no-normal',{folder:'shelf-no-normal',omit:'normal',uploads:7,
        m2:'13f6d301565ec391ba45682a479727d536e75ec57cacf03f0fd6b1f269cd4370'}],
    ['shelf-no-orm',{folder:'shelf-no-orm',omit:'orm',uploads:7,
        m2:'89ac74fa31b293dd584ed895ff752541364f01048e47e95f53e8af34a2ff8890'}]
]);

function variant(mode) {
    assert(variants.has(mode),'Unknown prop variant: '+mode);
    return variants.get(mode);
}

function mapping(report,inventory,mode='original') {
    const {omit}=variant(mode);
    assert.equal(report.revision,'723bfb0f129a76c2a916444cf6e56dc3e082d288');
    assert.equal(inventory.revision,report.revision);
    assert.deepEqual(report.skipped,[]);
    const materials = targets.map(material=>{
        const matches=report.imported.filter(row=>row.material===material);
        assert.equal(matches.length,1,material);
        const [{values,dependencies,maps}]=matches;
        const review=approved.find(row=>row.material===material);
        assert.deepEqual(dependencies,[{path:'materials/'+material+'.vmt',crc:review.vmt},
            {path:'materials/'+material+'.vtf',crc:review.vtf},...review.extra]
            .map(row=>({...row,source:'left4dead2/pak01_dir.vpk'})));
        assert.deepEqual(Object.keys(values).sort(),['albedo','normal','orm','source_digest']);
        assert.equal(values.source_digest,sourceDigest(material,dependencies));
        const original=inventory.rows.find(r=>r.hash===review.hash && r.material===material);
        assert.deepEqual(original.values,values);
        const normal=inventory.dds.find(r=>r.file===original.fields.normal);
        assert(normal.status==='normal_input' && normal.references.some(ref=>ref.hash===review.hash &&
            ref.pack==='local' && ref.channel==='normal' && ref.output===values.normal),'Expected a converted XY normal');
        for (const key of ['albedo','normal','orm']) {
            assert(/^[a-f0-9]{64}\.dds$/.test(values[key]));
            assert.equal(values[key],maps[key].sha256+'.dds');
        }
        const base=mode==='reference' ? {albedo:values.albedo} : {original_albedo:1};
        const fields={...base,normal:values.normal,orm:values.orm};
        if (material===shelf && omit) delete fields[omit];
        return {material,dependencies,fields};
    });
    return {revision:report.revision,materials};
}

function prepare(run,mode='original') {
    assert(/^[a-z0-9][a-z0-9-]{0,35}$/.test(run||''),'Usage: node scripts/remix-props.cjs batch-name ['+[...variants.keys()].join('|')+']');
    const batch=path.join(perf,'remix-batch-'+run), source=path.join(batch,'local');
    assert.equal(fs.realpathSync(source),source);
    const config=mapping(JSON.parse(fs.readFileSync(path.join(source,'report.json'))),
        JSON.parse(fs.readFileSync(path.join(batch,'inventory.json'))),mode);
    const out=path.join(perf,'remix-'+variant(mode).folder+'-'+run);
    fs.mkdirSync(out);
    const stage=path.join(out,'staging');
    const result=build(source,config,stage);
    assert.deepEqual(result.skipped,[]);
    assert.equal(result.imported.length,targets.length);
    assert.equal(fs.readdirSync(stage).filter(name=>name.endsWith('.dds')).length,variant(mode).uploads);
    for (const [i,item] of result.imported.entries()) {
        const {fields,material,dependencies}=config.materials[i];
        assert.deepEqual(item.values,{source_digest:sourceDigest(material,dependencies),...fields});
        for (const name of Object.values(fields).filter(v=>typeof v==='string'))
            assert(fs.readFileSync(path.join(source,name)).equals(fs.readFileSync(path.join(stage,name))));
    }
    fs.renameSync(stage,path.join(out,'local'));
    console.log(out,targets.length,mode);
}
function replay(mode,file,probe='1') {
    assert(probe==='0' || probe==='1');
    const root=path.join(perf,'remix-'+variant(mode).folder+'-m2-xy','local');
    const batch=path.join(perf,'remix-batch-m2-xy');
    const read=f=>fs.readFileSync(path.join(root,f));
    assert.equal(createHash('sha256').update(read('materials.kv')).digest('hex'),variant(mode).m2,
        'Changed m2-xy material manifest');
    const expected=mapping(require(path.join(batch,'local/report.json')),require(path.join(batch,'inventory.json')),mode);
    const {imported,skipped,revision}=JSON.parse(read('report.json'));
    assert.equal(revision,expected.revision);
    assert.deepEqual(skipped,[]);
    assert.deepEqual(imported.map(({material,dependencies,values:{source_digest,...fields}})=>
        ({material,dependencies,fields})),expected.materials);
    const report=require('./remix-evidence.cjs').inspect(fs.readFileSync(file,'utf8'),root,imported,read);
    assert.equal(report.drawn,4);
    assert.equal(report.uploads,variant(mode).uploads);
    assert(report.rows.every(r=>probe==='1' ? r.ibl.includes(1) : r.ibl.length===1 && r.ibl[0]===0));
    return imported;
}
if (require.main===module) {
    if (process.argv[2]==='--replay') console.log(JSON.stringify(replay(process.argv[3],process.argv[4],process.argv[5])));
    else prepare(process.argv[2],process.argv[3]);
}
module.exports={mapping,targets};
