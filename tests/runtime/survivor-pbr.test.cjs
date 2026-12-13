'use strict';
const test=require('node:test');
const assert=require('node:assert/strict');
const {mapping,verifySources,evidence}=require('../../scripts/survivor-pbr.cjs');
const {sourceDigest}=require('../../scripts/import-pbr.cjs');
const rows=mapping();
const lines=rows.slice(0,3).flatMap(({material,dependencies})=>[
    'PBR_PACK material='+material+' root=C:\\sample pack/local digest='+sourceDigest(material,dependencies),
    'DX11_PBR draw='+material+' roughness=0.720 metallic=0.000 normal=0 orm=0 ibl=0 levels=0 scale=1.0 bc5=0 roughness_map=0 kind=model'
]);
const passes=[0,1].map(i=>'DX11_PBR skinned='+rows[i].material+' projector='+i+' instance_palette='+i+' normal=0 ibl=0');
const log=[...lines,...passes].join('\r\n');

test('body pilot pins stock VMT, color and normal including update precedence',()=>{
    const deps=rows.flatMap(r=>r.dependencies);
    const index=new Map(deps.map(d=>[d.path,{...d}]));
    assert.equal(index.size,12);
    verifySources(rows,index);
    const updated=deps.find(d=>d.source.startsWith('update/'));
    assert.equal(updated.path,'materials/models/survivors/gambler/gambler_body.vtf');
    for (const d of deps) {
        index.set(d.path,{...d,crc:'00000000'});
        assert.throws(()=>verifySources(rows,index));
        index.set(d.path,d);
    }
    index.set(updated.path,{...updated,source:'left4dead2/pak01_dir.vpk'});
    assert.throws(()=>verifySources(rows,index));
});

test('body pilot requires distinct models and both successful skinning passes',()=>{
    assert.deepEqual(evidence(log).drawn,rows.slice(0,3).map(r=>r.material));
    for (const bad of [lines.join('\n'),log.replace(passes[0],''),log.replace(passes[1],''),
        log.replaceAll(rows[2].material,rows[0].material).replaceAll('bbf3562c','a6dbabd1'),
        log.replace('projector=1 instance_palette=1 normal=0 ibl=0','projector=1 instance_palette=1 normal=0 ibl=1')])
        assert.throws(()=>evidence(bad));
});

test('body pilot rejects foreign materials, mismatches and unexpected uploads',()=>{
    for (const bad of [log.replaceAll('coach_body','coach_head'),log.replace('digest=crc32:','digest=crc32:f'),
        log.replace('kind=model','kind=world'),log.replace('roughness=0.720','roughness=0.500'),
        log+'\nDX11_PBR fallback=bad',log+'\nPBR_DDS name=bad',log+'\nDX11: cannot upload texture'])
        assert.throws(()=>evidence(bad));
});

test('BC5 and constant-only passes cannot be mixed',()=>{
    const normal=log.replaceAll('normal=0','normal=1').replaceAll('bc5=0','bc5=1');
    assert.deepEqual(evidence(normal,true).passes,['0','1']);
    assert.throws(()=>evidence(normal));
    for (const bad of [log,normal.replace('normal=1','normal=0'),normal.replace('bc5=1','bc5=0'),
        normal.replace('instance_palette=1 normal=1','instance_palette=1 normal=0')])
        assert.throws(()=>evidence(bad,true));
});
