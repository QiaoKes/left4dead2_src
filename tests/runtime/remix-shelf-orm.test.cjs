'use strict';
const test=require('node:test');
const assert=require('node:assert/strict');
const {control,outputs}=require('../../scripts/remix-shelf-orm.cjs');
const {targets}=require('../../scripts/remix-props.cjs');
const shelf='models/props/cs_office/shelves_metal';
const input='cdecf526252f7e06eca8766bb7a31f2859b866bbef4bc69e29f368b851536190.dds';

function fixture() {
    return {materials:targets.map((material,i)=>({material,dependencies:[{path:material+'.vmt'}],
        fields:{original_albedo:1,normal:i+'.dds',orm:material===shelf?input:'other.dds'}}))};
}

test('four independent controls keep the original albedo and all non-shelf inputs',()=>{
    const base=fixture();
    assert.deepEqual(Object.keys(outputs),['recode','ao','roughness','metallic']);
    assert.equal(new Set(Object.values(outputs)).size,4);
    for (const [mode,sha] of Object.entries(outputs)) {
        assert.match(sha,/^[0-9a-f]{64}$/);
        const expected=fixture();
        expected.materials.find(row=>row.material===shelf).fields.orm=sha+'.dds';
        assert.deepEqual(control(base,mode),expected);
        assert.deepEqual(base,fixture());
    }
});

test('unknown controls, duplicate shelves, changed ORM and missing original albedo fail closed',()=>{
    assert.throws(()=>control(fixture(),'toString'));
    for (const change of [
        (base,row)=>base.materials.push(row),
        (base,row)=>base.materials.splice(base.materials.indexOf(row),1),
        (_,row)=>row.fields.orm='other.dds',
        (_,row)=>delete row.fields.original_albedo
    ]) {
        const base=fixture();
        change(base,base.materials.find(row=>row.material===shelf));
        assert.throws(()=>control(base,'ao'));
    }
});
