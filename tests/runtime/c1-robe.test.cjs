'use strict';
const {test} = require('node:test');
const assert = require('node:assert/strict');
const {config} = require('../../scripts/c1-robe.cjs');
const material='models/props_downtown/hanging_robe';
const row={material,dependencies:['c023d3f2','2d8551cd'].map((crc,i)=>({
    path:'materials/'+material+(i?'.vtf':'.vmt'),crc,source:'left4dead2/pak01_dir.vpk'
})),values:{source_digest:'crc32:dc882bb2',original_albedo:1,roughness:0.355,metallic:0.21499999}};

test('hotel controls change one robe scalar at a time',()=>{
    const fields=mode=>config(mode,row).materials[0].fields;
    assert.deepEqual(fields('scalar'),{original_albedo:1,roughness:0.355,metallic:0.21499999});
    assert.deepEqual(fields('dielectric'),{...fields('scalar'),metallic:0});
    assert.deepEqual(fields('cloth'),{...fields('dielectric'),roughness:0.72});
});
test('unreviewed robe parameters and changed source are refused',()=>{
    assert.throws(()=>config('other',row));
    assert.throws(()=>config('cloth',{...row,values:{...row.values,metallic:0}}));
    assert.throws(()=>config('cloth',{...row,dependencies:row.dependencies.slice(1)}));
});
test('cloth preset only extends the reviewed soft courtyard and body pack',()=>{
    const {options}=require('../../scripts/c1-materials.cjs');
    const base=['--tile','hdr01','--surface','soft-v1','--survivor','bc5-v1'];
    assert.equal(options([...base,'--robe','cloth']).robe,'cloth');
    assert.throws(()=>options(['--robe','cloth']));
    assert.throws(()=>options([...base,'--robe','scalar']));
});
