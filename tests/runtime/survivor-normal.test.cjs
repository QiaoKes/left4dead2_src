'use strict';
const assert=require('node:assert/strict');
const test=require('node:test');
const fs=require('node:fs');
const path=require('node:path');
const {createHash}=require('node:crypto');
const {validatePack,verifyUploads}=require('../../scripts/survivor-normal.cjs');

test('rejects a missing or modified body manifest before reading any map',t=>{
    const root=fs.mkdtempSync(path.join(require('node:os').tmpdir(),'survivor-normal-'));
    t.after(()=>fs.rmSync(root,{recursive:true,force:true}));
    assert.throws(()=>validatePack(root),/ENOENT/);
    fs.writeFileSync(path.join(root,'materials.kv'),'"Materials" {}');
    assert.throws(()=>validatePack(root),/Unexpected survivor BC5 manifest/);
});

const root=path.resolve(__dirname,'../../build/perf/survivor-pbr-body-bc5-v1/local');
test('checks reviewed BC5 uploads against exact local payloads, not filenames alone',
    {skip:!fs.existsSync(root)&&'Build the optional body-bc5-v1 fixture'},()=>{
    const rows=validatePack(root);
    const log=rows.flatMap(({material,values})=>{
        const file=path.join(root,values.normal);
        const key=createHash('md5').update(fs.readFileSync(file)).digest('hex');
        return [
            'PBR_DDS name=__dds/1/'+key+' size=2048x2048 levels=12 file='+file,
            'PBR_PACK material='+material+' root='+root+' digest='+values.source_digest,
            'DX11_PBR draw='+material+' roughness=0.720 metallic=0.000 normal=1 orm=0 ibl=0 levels=0 scale=1.0 bc5=1 roughness_map=0 kind=model'
        ];
    }).join('\n');
    assert.equal(verifyUploads(root,log),4);
    for (const bad of [log.replace('levels=12','levels=11'),log.replace('bc5=1','bc5=0'),
        log.replace('__dds/1/','__dds/0/'),log.replace(/__dds\/1\/.{32}/,'__dds/1/'+'0'.repeat(32)),
        log.replace(/^PBR_DDS .+\n/,''),log.replace('root='+root,'root='+root+'-other'),
        log+'\n'+log.split('\n')[0].replace(root,root+'-other')])
        assert.throws(()=>verifyUploads(root,bad));
});
