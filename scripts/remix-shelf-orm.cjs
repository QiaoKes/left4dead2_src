'use strict';

// Build and re-read only the four offline m2-xy shelf channel diagnostics.
const fs=require('node:fs');
const path=require('node:path');
const assert=require('node:assert/strict');
const {createHash}=require('node:crypto');
const {build,layout,sourceDigest}=require('./import-pbr.cjs');
const {mapping}=require('./remix-props.cjs');
const {inspect}=require('./remix-evidence.cjs');
const perf=path.resolve(__dirname,'../build/perf');
const root=path.join(perf,'remix-shelf-orm-v1');
const source=path.join(root,'source');
const base=path.join(perf,'remix-props-m2-xy/local');
const shelf='models/props/cs_office/shelves_metal';
const input='cdecf526252f7e06eca8766bb7a31f2859b866bbef4bc69e29f368b851536190';
const outputs={
    recode:'d26af6381ce6188abf55aaaf06833da79cebfecb17073c3db451eb2c4de2c075',
    ao:'4f7a969e2d92f9d8042955a4f6df3f180b920453628f222d0f76ef5d7745fac4',
    roughness:'e945411886e75166005bb48beabf93a62de7155ee8671b7e77b062cf39a8ea73',
    metallic:'a32a75681d9b8fa3915069ca8337ab501bb28abb7754fff194f28716eab10c9d'
};
const read=(dir,file)=>fs.readFileSync(path.join(dir,file));
const sha=data=>createHash('sha256').update(data).digest('hex');

function control(original,mode) {
    assert(Object.hasOwn(outputs,mode),'Unknown shelf control');
    const config=structuredClone(original);
    const matches=config.materials.filter(r=>r.material===shelf);
    assert.equal(matches.length,1);
    const {fields}=matches[0];
    assert.equal(fields.original_albedo,1);
    assert.equal(fields.orm,input+'.dds');
    fields.orm=outputs[mode]+'.dds';
    return config;
}

function original() {
    for (const dir of [base,root,source]) assert.equal(fs.realpathSync(dir),dir);
    assert.equal(sha(read(base,'materials.kv')),'a66cf5ce015784eab8f0a531a3279f00f5f0202cd9b11b9982e585fb86d77da6');
    assert.equal(sha(read(base,input+'.dds')),input);
    const batch=path.join(perf,'remix-batch-m2-xy');
    return mapping(JSON.parse(read(batch,'local/report.json')),JSON.parse(read(batch,'inventory.json')));
}

function verify(mode,config,local) {
    const manifest=read(base,'materials.kv').toString().replace(input,outputs[mode]);
    assert.equal(read(local,'materials.kv').toString(),manifest);
    const {imported,revision,skipped}=JSON.parse(read(local,'report.json'));
    assert.equal(revision,config.revision);
    assert.deepEqual(skipped,[]);
    assert.equal(imported.length,4);
    const expected=new Set(['materials.kv','report.json']);
    for (const [index,{material,fields,dependencies}] of config.materials.entries()) {
        const row=imported[index];
        assert.equal(row.material,material);
        assert.deepEqual(row.dependencies,dependencies);
        assert.deepEqual(row.values,{source_digest:sourceDigest(material,dependencies),...fields});
        for (const channel of ['normal','orm']) {
            const name=fields[channel],data=read(local,name);
            assert.equal(sha(data)+'.dds',name);
            expected.add(name);
            if (name===outputs[mode]+'.dds') {
                const info=layout(data,'orm');
                assert.deepEqual([info.width,info.height,info.format,info.levels],[1024,1024,98,11]);
            } else assert(data.equals(read(base,name)),name);
        }
    }
    assert.deepEqual(new Set(fs.readdirSync(local)),expected);
    return imported;
}

function prepare() {
    const baseline=original();
    const audit=JSON.parse(read(root,'encode.json'));
    assert.equal(audit.input,input);
    assert.deepEqual(audit.outputs,outputs);
    assert.deepEqual(audit.levels.map(r=>r.size),Array.from({length:11},(_,i)=>1024>>i));
    for (const {fields} of baseline.materials) for (const name of [fields.normal,fields.orm]) {
        if (name!==input+'.dds') fs.copyFileSync(path.join(base,name),path.join(source,name),fs.constants.COPYFILE_EXCL);
    }
    for (const mode of Object.keys(outputs)) {
        const config=control(baseline,mode);
        const bytes=read(source,mode+'.dds');
        assert.equal(sha(bytes),outputs[mode]);
        fs.writeFileSync(path.join(source,outputs[mode]+'.dds'),bytes,{flag:'wx'});
        const dir=path.join(root,mode),stage=path.join(dir,'staging');
        fs.mkdirSync(dir);
        build(source,config,stage);
        verify(mode,config,stage);
        fs.renameSync(stage,path.join(dir,'local'));
        console.log(dir,sha(read(dir,'local/materials.kv')));
    }
}

function replay(mode,file) {
    const config=control(original(),mode);
    const local=path.join(root,mode,'local');
    const rows=verify(mode,config,local);
    const result=inspect(fs.readFileSync(file,'utf8'),local,rows,name=>read(local,name));
    assert.deepEqual([result.selected,result.drawn,result.uploads],[4,4,8]);
    assert(result.rows.every(row=>row.ibl.includes(1)));
    return result;
}

if (require.main===module) {
    const [action,mode,file]=process.argv.slice(2);
    if (action==='--replay') console.log(JSON.stringify(replay(mode,file)));
    else if (action==='--build') prepare();
    else throw new Error('Use --build or --replay mode console.log');
}
module.exports={control,outputs};
