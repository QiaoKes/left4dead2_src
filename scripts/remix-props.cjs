'use strict';

// Isolate one input at a time for the four hotel props. Read an already
// verified XY batch, with no conversion or changes to the original pack.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const {build,sourceDigest} = require('./import-pbr.cjs');
const approved = require('./remix-reviewed.json');
const targets = ['models/props_equipment/sleeping_bag1','models/props_equipment/sleeping_bag2',
    'models/props/cs_office/shelves_metal','models/props_urban/ashtray_stand001'];
const perf = path.resolve(__dirname,'../build/perf');

function mapping(report,inventory,mode='original') {
    assert(['original','reference'].includes(mode));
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
        const base=mode==='original' ? {original_albedo:1} : {albedo:values.albedo};
        return {material,dependencies,fields:{...base,normal:values.normal,orm:values.orm}};
    });
    return {revision:report.revision,materials};
}

function prepare(run,mode='original') {
    assert(/^[a-z0-9][a-z0-9-]{0,35}$/.test(run||''),'Usage: node scripts/remix-props.cjs batch-name [original|reference]');
    const batch=path.join(perf,'remix-batch-'+run), source=path.join(batch,'local');
    assert.equal(fs.realpathSync(source),source);
    const config=mapping(JSON.parse(fs.readFileSync(path.join(source,'report.json'))),
        JSON.parse(fs.readFileSync(path.join(batch,'inventory.json'))),mode);
    const out=path.join(perf,(mode==='reference'?'remix-reference-':'remix-props-')+run);
    fs.mkdirSync(out);
    const stage=path.join(out,'staging');
    const result=build(source,config,stage);
    assert.deepEqual(result.skipped,[]);
    assert.equal(result.imported.length,targets.length);
    for (const [i,item] of result.imported.entries()) {
        const {fields,material,dependencies}=config.materials[i];
        assert.deepEqual(item.values,{source_digest:sourceDigest(material,dependencies),...fields});
        for (const name of Object.values(fields).filter(v=>typeof v==='string'))
            assert(fs.readFileSync(path.join(source,name)).equals(fs.readFileSync(path.join(stage,name))));
    }
    fs.renameSync(stage,path.join(out,'local'));
    console.log(out,targets.length,mode);
}
if (require.main===module) prepare(process.argv[2],process.argv[3]);
module.exports={mapping,targets};
