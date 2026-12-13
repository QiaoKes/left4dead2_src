'use strict';
const test=require('node:test');
const assert=require('node:assert/strict');
const {createHash}=require('node:crypto');
const {sourceDigest}=require('../../scripts/import-pbr.cjs');
const {patch,match}=require('../../scripts/c1-tile.cjs');
const {checkBindings}=require('../../scripts/c1-materials.cjs');

function fixture(atrium=false) {
    const map=atrium?'c1m4_atrium':'c1m3_mall';
    const coord=atrium?'-4462_-3711_65':'3734_-707_8';
    const pak='maps/'+map+'.bsp',stock='left4dead2/pak01_dir.vpk';
    const root='materials/tile/tile_mall_floor00.vmt';
    const file='materials/maps/'+map+'/tile/tile_mall_floor00_'+coord+'.vmt';
    const fields={$basetexture:'tile/tile_mall_floor00',$bumpmap:'tile/tile_mall_floor00_height-ssbump',
        $envmap:'maps/'+map+'/c'+coord,$ssbump:'1',$normalmapalphaenvmapmask:'1',
        $envmaptint:'[.125 .125 .125]',$surfaceprop:'tile','%keywords':'l4d2'};
    const inputs=['$basetexture','$bumpmap','$envmap'].map(key=>({key,path:'materials/'+fields[key]+'.vtf'}));
    const chain=[{path:file,source:pak,crc:atrium?'f5e80d26':'7e41adc2'},{path:root,source:stock,crc:'2c5047e1'}];
    const row={root,file,chain,fields,inputs,world:true,complex:false,shader:'lightmappedgeneric'};
    const hdr=inputs[2].path.replace('.vtf','.hdr.vtf');
    const files=new Map([
        [inputs[0].path,{source:stock,crc:'3f5c0b39',width:512,height:512,mips:10,format:13}],
        [inputs[1].path,{source:stock,crc:'9fa6cd60',width:512,height:512,mips:10,format:15}],
        [inputs[2].path,{source:pak,crc:'c01abb64',width:32,height:32,mips:6,format:15}],
        [hdr,{source:pak,crc:atrium?'21bd9ae1':'dbb1a61a',width:32,height:32,mips:6,format:24}]
    ]);
    return {row,files,hdr,read:()=>patch(map,row,k=>files.get(k))};
}

test('exact Patch name, base include and colocated HDR follow the LDR probe',()=>{
    for (const atrium of [false,true]) {
        const {read,hdr}=fixture(atrium);
        const {material,dependencies,fields}=read();
        assert.equal(dependencies.length,6);
        assert.equal(dependencies[5].path,hdr);
        assert.equal(sourceDigest(material,dependencies),atrium?'crc32:22ca9cb3':'crc32:f84f490f');
        assert.deepEqual(fields,{original_albedo:1,normal:'normal.dds'});
    }
});

test('missing or cross-map inputs, foreign VMT and altered masks are rejected',()=>{
    for (const key of fixture().files.keys()) {
        const f=fixture();
        f.files.delete(key);
        assert.throws(f.read);
    }
    for (const change of [
        f=>f.files.get(f.hdr).source='maps/c1m4_atrium.bsp',
        f=>f.files.get(f.hdr).format=15,
        f=>f.row.chain[1].crc='00000000',
        f=>f.row.file=f.row.root,
        f=>f.row.fields.$normalmapalphaenvmapmask='0',
        f=>f.row.fields.$envmap='env_cubemap',
        f=>f.row.inputs.reverse(),
        f=>f.row.complex=true
    ]) {
        const f=fixture();
        change(f);
        assert.throws(f.read);
    }
});

test('matching requires both focus draws with ordered complete runtime source records',()=>{
    const root='tile test/local',data=Buffer.alloc(148+48);
    for (const [at,value] of Object.entries({0:0x20534444,4:124,8:0xa1007,12:4,16:4,20:16,28:3,
        76:32,80:4,84:0x30315844,108:0x401008,128:83,132:3,140:1})) data.writeUInt32LE(value,+at);
    const hash=name=>createHash(name).update(data).digest('hex');
    const normal=hash('sha256')+'.dds';
    const lines=['PBR_DDS name=__dds/1/'+hash('md5')+' size=4x4 levels=3 file='+root+'/'+normal];
    const rows=[false,true].map(atrium=>{
        const {material,dependencies}=fixture(atrium).read();
        const digest=sourceDigest(material,dependencies);
        for (const dep of dependencies) lines.push('PBR_SOURCE path='+dep.path+' source='+dep.source+' crc='+dep.crc);
        lines.push('PBR_DIGEST material='+material+' digest='+digest,
            'PBR_PACK material='+material+' root='+root+' digest='+digest,
            'DX11_PBR draw='+material+' roughness=0.500 metallic=0.000 normal=1 orm=0 ibl=1 bc5=1 roughness_map=0 kind=world');
        return {material,dependencies,values:{source_digest:digest,normal,original_albedo:1}};
    });
    const verify=log=>match(log,root,rows,()=>data);
    const log=lines.join('\r\n');
    assert.equal(verify(log).verified,2);
    assert.throws(()=>verify(lines.slice(0,-1).join('\n')),/Missing draw/);
    assert.throws(()=>verify(log.replace('dbb1a61a','00000000')));
    assert.throws(()=>verify(lines.filter(l=>!l.includes('.hdr.vtf')).join('\n')));
    assert.throws(()=>verify(log.replace(/root=tile test/g,'root=other')));
    assert.throws(()=>verify(log+'\nPBR_PACK material='+rows[0].material+' reason=unresolved_source'));
    assert.throws(()=>verify(log+'\nDX11_PBR fallback='+rows[0].material+' reason=unsupported_material'));
});

test('combined preview distinguishes non-visible Patch bindings from required focus draws',()=>{
    const rows=Array.from({length:27},(_,i)=>({material:'base/'+i,status:'drawn'}));
    const lines=[];
    for (let i=0;i<24;i++) {
        const {material,dependencies}=fixture(i>=6).read();
        const focus=i===0||i===6;
        const name=focus?material:material+'_'+i;
        dependencies[0].path='materials/'+name+'.vmt';
        rows.push({material:name,dependencies,status:focus?'drawn':'bound'});
        for (const d of dependencies) lines.push('PBR_SOURCE path='+d.path+' source='+d.source+' crc='+d.crc);
        lines.push('PBR_DIGEST material='+name+' digest='+sourceDigest(name,dependencies));
    }
    const log=lines.join('\n'),report={rows,selected:51,uploads:46};
    const result=checkBindings(log,rows,report);
    assert.equal(result.verifiedPatches,24);
    assert.equal(result.boundOnly.length,22);
    assert.throws(()=>checkBindings(log,rows,{...report,uploads:45}));
    rows[27].status='bound';
    assert.throws(()=>checkBindings(log,rows,report),/Missing draw/);
    rows[27].status='drawn';
    rows[28].status='unseen';
    assert.throws(()=>checkBindings(log,rows,report),/Missing Patch binding/);
});
