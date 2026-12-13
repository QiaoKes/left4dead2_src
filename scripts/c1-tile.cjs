'use strict';

// A separate, stock-only fixture. Never alias an include to all its map variants.
const fs=require('node:fs');
const path=require('node:path');
const assert=require('node:assert/strict');
const {createHash}=require('node:crypto');
const {execFileSync}=require('node:child_process');
const {inspectMap,stock}=require('./c1-materials.cjs');
const {indexVpk}=require('./world-pbr.cjs');
const {sourceDigest,build,layout}=require('./import-pbr.cjs');
const {inspect}=require('./remix-evidence.cjs');
const perf=path.resolve(__dirname,'../build/perf');
const base='materials/tile/tile_mall_floor00';
const bump=base+'_height-ssbump.vtf';
const source='left4dead2/pak01_dir.vpk';
const sha=data=>createHash('sha256').update(data).digest('hex');
const manifestHash='d727afa66d6501f716a122514e5ff103fabf23de14d25e546bd9ed8495f4e0e3';
const maps={
    c1m3_mall:{count:6,faces:512,focus:'3734_-707_8',sha:'51ea0be7f18ea692f9584a28ae70aaf7165e25736c23971f0da985861841458a'},
    c1m4_atrium:{count:18,faces:229,focus:'-4462_-3711_65',sha:'faaf9041d73eafc3db3a50464f80b049433bf9b6f3c6be25e5ba3331aadf8969'}
};

function patch(name,row,lookup) {
    assert(Object.hasOwn(maps,name) && row.world && !row.complex && row.shader==='lightmappedgeneric');
    assert.equal(row.root,base+'.vmt');
    const key=/^materials\/maps\/(c1m3_mall|c1m4_atrium)\/tile\/tile_mall_floor00_(-?\d+_-?\d+_-?\d+)\.vmt$/.exec(row.file);
    assert(key && key[1]===name,'Unexpected Patch '+row.file);
    const probe='maps/'+name+'/c'+key[2],pak='maps/'+name+'.bsp';
    assert.deepEqual({...row.fields},{$basetexture:'tile/tile_mall_floor00',$ssbump:'1',
        $bumpmap:'tile/tile_mall_floor00_height-ssbump',$normalmapalphaenvmapmask:'1',
        $envmaptint:'[.125 .125 .125]',$envmap:probe,$surfaceprop:'tile','%keywords':'l4d2'});
    assert.deepEqual(row.chain,[{path:row.file,source:pak,crc:row.chain[0].crc},
        {path:base+'.vmt',source,crc:'2c5047e1'}]);
    const expected=[
        ['$basetexture',base+'.vtf',source,'3f5c0b39',512,10,13],
        ['$bumpmap',bump,source,'9fa6cd60',512,10,15],
        ['$envmap','materials/'+probe+'.vtf',pak,'c01abb64',32,6,15]
    ];
    assert.deepEqual(row.inputs,expected.map(([key,path])=>({key,path})));
    const dependencies=[...row.chain];
    for (const [,path,origin,crc,size,mips,format] of expected) {
        assert.deepEqual(lookup(path),{source:origin,crc,width:size,height:size,mips,format},path);
        dependencies.push({path,source:origin,crc});
    }
    // LoadCubeMap adds .hdr in HDR mode. In both modes bind the pair to
    // this exact BSP, even though the stock LDR placeholders are identical.
    const hdr='materials/'+probe+'.hdr.vtf',entry=lookup(hdr);
    assert(entry && /^[0-9a-f]{8}$/.test(entry.crc),'Missing HDR probe '+hdr);
    assert.deepEqual(entry,{source:pak,crc:entry.crc,width:32,height:32,mips:6,format:24},hdr);
    dependencies.push({path:hdr,source:pak,crc:entry.crc});
    const material=row.file.slice(10,-4);
    return {material,dependencies,fields:{original_albedo:1,normal:'normal.dds'}};
}

function collect() {
    const files=stock(new Set([base+'.vmt',base+'.vtf',bump])),materials=[];
    const coverage=[];
    for (const [name,spec] of Object.entries(maps)) {
        const {sha256,refs,embedded}=inspectMap(name,files,[]);
        assert.equal(sha256,spec.sha,'Unreviewed map '+name);
        const rows=refs.filter(r=>r.root===base+'.vmt');
        assert.equal(rows.length,spec.count);
        assert.equal(rows.reduce((sum,r)=>sum+r.faces,0),spec.faces);
        for (const row of rows) {
            const entry=patch(name,row,key=>embedded.get(key)||files.get(key));
            materials.push(entry);
            coverage.push({material:entry.material,faces:row.faces,probe:row.fields.$envmap,
                digest:sourceDigest(entry.material,entry.dependencies)});
        }
    }
    return {materials,coverage};
}

function prepare(run,python) {
    assert(/^[a-z0-9][a-z0-9-]{0,35}$/.test(run||'') && python,'Usage: node scripts/c1-tile.cjs run-name python');
    assert.equal(fs.realpathSync(perf),perf);
    const {materials,coverage}=collect();
    const root=path.join(perf,'c1-tile-'+run);
    const file=path.join(perf,'../windows/x64/release/game',source);
    const selected=new Map();
    indexVpk(file,new Set([bump]),selected);
    const input=selected.get(bump).data;
    fs.mkdirSync(root);
    const normal=JSON.parse(execFileSync(python,[path.join(__dirname,'c1-tile-normal.py'),run],{input}));
    const info=layout(fs.readFileSync(path.join(root,'normal.dds')),'normal');
    assert.equal(sha(input),normal.inputSha256);
    assert.deepEqual([info.width,info.height,info.levels,info.format,info.sha256],[512,512,10,83,normal.sha256]);
    const stage=path.join(root,'staging');
    const result=build(root,{revision:'stock-c1-tile-ssbump-v2',materials},stage);
    assert.deepEqual(result.skipped,[]);
    assert.equal(result.imported.length,24);
    assert.deepEqual(fs.readdirSync(stage).sort(),[normal.sha256+'.dds','materials.kv','report.json'].sort());
    const manifest=sha(fs.readFileSync(path.join(stage,'materials.kv')));
    assert.equal(manifest,manifestHash,'Changed stock tile manifest or BC5 payload');
    fs.writeFileSync(path.join(root,'audit.json'),JSON.stringify({manifest,maps,normal,coverage},null,2)+'\n',{flag:'wx'});
    fs.renameSync(stage,path.join(root,'local'));
    console.log(root,manifest,normal.sha256);
}

function match(log,root,imported,read) {
    const report=inspect(log,root,imported,read);
    assert.equal(report.uploads,1,'Expected one shared BC5 payload');
    return {...report,verified:verifySources(log,imported,report.rows)};
}

function verifySources(log,imported,rows) {
    const byName=new Map(imported.map(r=>[r.material,r]));
    const verified=new Set();
    let records=[];
    for (const line of log.split(/\r?\n/)) {
        const input=/^PBR_SOURCE path=(\S+) source=(.+) crc=([a-f0-9]{8})$/.exec(line);
        if (input) records.push({path:input[1],source:input[2],crc:input[3]});
        const failure=/^(?:PBR_PACK material|DX11_PBR fallback)=(\S+) .*reason=(\S+)/.exec(line);
        if (failure && byName.has(failure[1])) assert.fail(line);
        const digest=/^PBR_DIGEST material=(\S+) digest=(\S+)$/.exec(line);
        if (!digest) continue;
        const row=byName.get(digest[1]);
        if (row) {
            assert.equal(row.dependencies.length,6);
            assert.deepEqual(records,row.dependencies,row.material);
            assert.equal(digest[2],sourceDigest(row.material,records));
            verified.add(row.material);
        }
        records=[];
    }
    for (const row of rows) if (byName.has(row.material)) {
        assert.notEqual(row.status,'unseen','Missing Patch binding '+row.material);
        assert(verified.has(row.material),row.material);
    }
    assert.equal(verified.size,imported.length,'Incomplete Patch source evidence');
    const focus=Object.entries(maps).map(([name,spec])=>'maps/'+name+'/tile/tile_mall_floor00_'+spec.focus);
    for (const material of focus) assert(rows.some(r=>r.material===material && r.status==='drawn'),'Missing draw '+material);
    return verified.size;
}

if (require.main===module) {
    const [arg,a,b]=process.argv.slice(2);
    if (arg==='--match') {
        const root=fs.realpathSync(a);
        const {revision,imported,skipped}=JSON.parse(fs.readFileSync(path.join(root,'report.json')));
        assert.equal(sha(fs.readFileSync(path.join(root,'materials.kv'))),manifestHash);
        assert.equal(revision,'stock-c1-tile-ssbump-v2');
        assert.deepEqual(skipped,[]);
        const expected=collect().materials;
        assert.deepEqual(imported.map(({material,dependencies})=>({material,dependencies})),
            expected.map(({material,dependencies})=>({material,dependencies})));
        for (const row of imported) assert.deepEqual(row.values,{source_digest:sourceDigest(row.material,row.dependencies),
            original_albedo:1,normal:'280d9072101d88e9e1d3c06680c37babea2af7487e21798dbf9c1ca0a0caa2e7.dds'});
        const result=match(fs.readFileSync(b,'utf8'),root,imported,name=>fs.readFileSync(path.join(root,name)));
        console.log(JSON.stringify(result,null,2));
    } else prepare(arg,a);
}
module.exports={patch,collect,match,verifySources,manifestHash};
