'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const {mapping,targets} = require('../../scripts/remix-props.cjs');
const approved = require('../../scripts/remix-reviewed.json');
const {sourceDigest} = require('../../scripts/import-pbr.cjs');

function fixture() {
    const revision='723bfb0f129a76c2a916444cf6e56dc3e082d288';
    const inventory={revision,rows:[],dds:[]};
    const imported=targets.map((material,i)=>{
        const r=approved.find(row=>row.material===material);
        const dependencies=[{path:'materials/'+material+'.vmt',crc:r.vmt},
            {path:'materials/'+material+'.vtf',crc:r.vtf},...r.extra]
            .map(row=>({...row,source:'left4dead2/pak01_dir.vpk'}));
        const maps={normal:{sha256:String(i).repeat(64)},orm:{sha256:String(i+4).repeat(64)},albedo:{sha256:'a'.repeat(64)}};
        const values={source_digest:sourceDigest(material,dependencies),normal:maps.normal.sha256+'.dds',
            orm:maps.orm.sha256+'.dds',albedo:maps.albedo.sha256+'.dds'};
        const normal='source-'+i+'.dds';
        inventory.rows.push({hash:r.hash,material,fields:{normal},values:{...values}});
        inventory.dds.push({file:normal,status:'normal_input',references:[
            {hash:r.hash,pack:'local',channel:'normal',output:values.normal}]});
        return {material,dependencies,maps,values};
    });
    return [{revision,imported,skipped:[]},inventory];
}

test('Change only the base texture on the four selected hotel models',()=>{
    const [report,inventory]=fixture();
    const rows=mapping(report,inventory).materials;
    const reference=mapping(report,inventory,'reference').materials;
    assert.equal(rows.length,4);
    rows.forEach(({fields,dependencies},i)=>{
        const item=report.imported[i];
        assert.deepEqual(fields,{original_albedo:1,normal:item.values.normal,orm:item.values.orm});
        assert.deepEqual(dependencies,item.dependencies);
        const {source_digest,...expected}=item.values;
        assert.deepEqual(reference[i].fields,expected);
    });
});

test('shelf controls remove exactly one reviewed input and keep the other three models intact',()=>{
    const args=fixture(), original=structuredClone(args);
    const baseline=mapping(...args);
    for (const channel of ['normal','orm']) {
        const expected=structuredClone(baseline);
        const shelf=expected.materials.find(r=>r.material==='models/props/cs_office/shelves_metal');
        delete shelf.fields[channel];
        const control=mapping(...args,'shelf-no-'+channel);
        assert.deepEqual(control,expected);
        assert.deepEqual(args,original);
        const invalid=structuredClone(args);
        invalid[0].imported.find(r=>r.material===shelf.material).maps[channel].sha256='f'.repeat(64);
        assert.throws(()=>mapping(...invalid,'shelf-no-'+channel));
    }
});

test('Reject direct Remix normals, stale dependencies, changed output or missing/duplicate targets',()=>{
    assert.throws(()=>mapping(...fixture(),'invalid'));
    for (const change of [
        (r,a)=>a.dds[0].status='copied',
        (r,a)=>a.dds[0].references[0].output='other.dds',
        r=>r.imported[0].dependencies.pop(),
        r=>r.imported[0].maps.orm.sha256='a'.repeat(64),
        r=>r.imported[0].values.metallic=1,
        r=>r.imported.push(r.imported[0]),
        r=>r.imported.pop()
    ]) {
        const args=fixture();
        change(...args);
        assert.throws(()=>mapping(...args));
    }
});
