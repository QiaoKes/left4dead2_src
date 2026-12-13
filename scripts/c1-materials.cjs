'use strict';

// Offline only. The tested C1 pack is independent of the runtime ZIP.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const {createHash} = require('node:crypto');
const {build,layout,sourceDigest} = require('./import-pbr.cjs');
const {indexVpk} = require('./world-pbr.cjs');
const {targets:excluded} = require('./remix-props.cjs');
const perf = path.resolve(__dirname,'../build/perf');
const game = path.resolve(perf,'../windows/x64/release/game');
const folders = ['update','left4dead2_dlc3','left4dead2_dlc2','left4dead2_dlc1','left4dead2'];
const maps = ['c1m1_hotel','c1m2_streets','c1m3_mall','c1m4_atrium'];
const sha = data=>createHash('sha256').update(data).digest('hex');
const json = file=>JSON.parse(fs.readFileSync(file));
const write = (file,value)=>fs.writeFileSync(file,JSON.stringify(value,null,2)+'\n',{flag:'wx'});
const manifests = {
    'soft-v1-tile-bc5-v1-cloth':'cbe684087a7e06aed22dcf51876733c605425785237e9c6a51380bc52cecdc30',
    fixed:'cea1e190eb6f01e45026e342c81c6eaf935395dcb8058d749401345b0190f7a4',
    bsp:'d2658f80a92cb85394dd067a8353f7d3256f0794c7b03902210296d29c784af9',
    'bsp-tile':'88ba07b7f98556e9c2922de8aabd26fafad770f92bb57e1942c053c2647cd9f3',
    'soft-v1':'2d3456690cd97490903d15529ba61b033d2c1307781a19e0dee9aa60ea12b80d',
    'soft-v1-tile':'7e657696c821fab6e72b987b62045a575b9162521f1cebba3b0bce5c1dfa32d7',
    'soft-v2':'187e87829d037697e0ace9110cf996943bd5ecccb4ac77657c0380945c01039d',
    'soft-v2-tile':'80fc21bf78b49e87031c9339f7edbcf3982c1165de9ec19672a823fad1ff4973',
    'bsp-bc5-v1':'ed2a48f49309674df6ebf001aa2436f8f5cf67db540566cd01c5b196e5e5f590',
    'bsp-tile-bc5-v1':'858cd5e3662d2e79c45d6155cc27d3e53633146d0150df2b44b89f855f263df5',
    'soft-v1-bc5-v1':'64aa02242d2ee1719bd0ba2b780c9c4894ab9cec4f378e00e7a1a545a6686926',
    'soft-v1-tile-bc5-v1':'dd1762fb3338b04720749ab0de528e0f9f729de2f8a92dd82a8a6ca1f51e8d36',
    'soft-v2-bc5-v1':'82bd0eab74465ca118f800b055c67b175f88915c831234f834a043a0e10005ec',
    'soft-v2-tile-bc5-v1':'920995f51054fdfa89e0c444c440edcb1030839446a96a16983c4711850534a3'
};

function counts({tile,survivor}) {
    const extra=survivor?4:0;
    return {materials:(tile?51:27)+extra,files:(tile?46:45)+extra};
}

function variant({probeMode,tile,surface,survivor,robe}) {
    assert(['bsp','fixed'].includes(probeMode));
    assert(tile===undefined || /^[a-z0-9][a-z0-9-]{0,35}$/.test(tile));
    assert(surface===undefined || ['soft-v1','soft-v2'].includes(surface));
    assert(survivor===undefined || survivor==='bc5-v1');
    assert(probeMode==='bsp'||(!surface&&!tile&&!survivor),'Fixed probe is a historical comparison only');
    assert(robe===undefined || (robe==='cloth' && surface==='soft-v1' && tile && survivor==='bc5-v1'),
        'The robe control requires the reviewed 55-material soft-v1 combination');
    return (surface||probeMode)+(tile?'-tile':'')+(survivor?'-'+survivor:'')+(robe?'-'+robe:'');
}

function select(row,folder,mode='bsp') {
    assert(['bsp','fixed'].includes(mode),'Unknown probe mode');
    const {material,dependencies,values,maps:images}=row;
    if (excluded.includes(material)) return null;
    const {source_digest,...fields}=values;
    if (material==='concrete/concrete_floor_02') {
        assert.equal(fields.probe,'maps/c1m2_streets/c2432_5120_489');
        if (mode==='bsp') delete fields.probe;
    } else assert(!Object.hasOwn(fields,'probe'),'Unexpected map-specific probe');
    assert.equal(source_digest,sourceDigest(material,dependencies),material);
    for (const [key,info] of Object.entries(images)) {
        assert(/^[0-9a-f]{64}$/.test(info.sha256) && fields[key]===info.sha256+'.dds',material+'/'+key);
        fields[key]=folder+'/'+fields[key];
    }
    for (const [key,value] of Object.entries(fields))
        if (typeof value==='string' && key!=='probe') assert(Object.hasOwn(images,key),'Untracked DDS: '+material);
    return {material,dependencies,fields};
}

function prepare(root,options) {
    const {probeMode:mode,surface,tile,survivor}=options;
    const key=variant(options);
    const inputs=[['remix-batch-m2-xy/local',22,18],['remix-batch-m2-xy/stock/local',8,8],
        [surface?'courtyard-packs/'+surface+'/soft/local':'courtyard-packs/channels-v1/bc4-half/local',1,1]];
    if (tile) inputs.push(['c1-tile-'+tile+'/local',24,24]);
    if (survivor) inputs.push(['survivor-pbr-body-'+survivor+'/local',4,4]);
    const materials=[], sources=[];
    for (const [folder,total,kept] of inputs) {
        const file=path.join(perf,folder,'report.json');
        const {revision,imported,skipped}=json(file);
        assert.deepEqual(skipped,[]);
        assert.equal(imported.length,total);
        if (folder.startsWith('survivor-pbr-')) require('./survivor-normal.cjs').validatePack(path.join(perf,folder));
        if (folder.startsWith('c1-tile-')) {
            assert.equal(revision,'stock-c1-tile-ssbump-v2');
            assert.equal(sha(fs.readFileSync(path.join(perf,folder,'materials.kv'))),require('./c1-tile.cjs').manifestHash);
        }
        const selected=imported.map(row=>{
            if (options.robe && row.material==='models/props_downtown/hanging_robe')
                return require('./c1-robe.cjs').config(options.robe,row).materials[0];
            return select(row,folder,mode);
        }).filter(Boolean);
        assert.equal(selected.length,kept);
        sources.push({folder,revision,sha256:sha(fs.readFileSync(file)),materials:selected.map(r=>r.material)});
        materials.push(...selected);
    }
    const stage=path.join(root,'staging');
    const result=build(perf,{revision:'c1quick01-'+key,materials},stage);
    assert.deepEqual(result.skipped,[]);
    assert.equal(result.imported.length,counts(options).materials);
    const files=new Set();
    for (const {values,maps:images} of result.imported) {
        for (const [key,info] of Object.entries(images)) {
            const file=values[key];
            assert.equal(layout(fs.readFileSync(path.join(stage,file)),key).sha256,info.sha256);
            files.add(file);
        }
    }
    assert.equal(files.size,counts(options).files);
    const digest=sha(fs.readFileSync(path.join(stage,'materials.kv')));
    assert.equal(digest,manifests[key],'Changed C1 candidate selection or DDS');
    write(path.join(root,'sources.json'),{manifest:digest,...options,sources,excluded});
    fs.renameSync(stage,path.join(root,'local'));
    console.log(root,result.imported.length,'materials',files.size,'DDS',digest);
    return result.imported;
}

const {crc32,inflateRawSync} = require('node:zlib');
const hex = n=>n.toString(16).padStart(8,'0');
const textures=['$basetexture','$bumpmap','$detail','$envmapmask','$selfillummask','$albedo',
    '$envmap','$bumpmap2','$bumpmask','$basetexture2','$lightwarptexture','$blendmodulatetexture'];

function parseVmt(bytes) {
    const text=bytes.toString('utf8').replace(/^\uFEFF/,'').replace(/\/\*[\s\S]*?\*\/|\/\/[^\r\n]*/g,'');
    const words=(text.match(/"[^"]*"|[{}]|[^\s"{}]+/g)||[]).map(s=>s.replace(/^"|"$/g,'').toLowerCase().replaceAll('\\','/'));
    let i=1,complex=false;
    function block(depth) {
        if (depth>16 || words[i++]!=='{') throw Error('Invalid VMT block');
        const fields=Object.create(null);
        while (i<words.length && words[i]!=='}') {
            const key=words[i++];
            if (key.startsWith('[')) {complex=true;continue;}
            if (Object.hasOwn(fields,key) || key.includes('?')) complex=true;
            if (i>=words.length || words[i]==='}') throw Error('Missing VMT value');
            fields[key]=words[i]==='{'?block(depth+1):words[i++];
        }
        if (words[i++]!=='}') throw Error('Unterminated VMT');
        return fields;
    }
    let fields={};
    try {fields=block(0);} catch {complex=true;}
    return {shader:words[0],fields,complex:complex||i!==words.length};
}

function resolve(file,lookup,stack=[]) {
    assert(stack.length<32 && !stack.includes(file),'Cyclic Patch: '+file);
    const entry=lookup(file);
    if (!entry) return {root:file,shader:'missing',fields:{},chain:[],complex:true};
    const {shader,fields,complex}=entry.material;
    const dep={path:file,source:entry.source,crc:entry.crc};
    if (shader!=='patch' || typeof fields.include!=='string')
        return {root:file,shader,fields,chain:[dep],complex};
    const parent=fields.include.replace(/^materials\//,'').replace(/\.vmt$/,'');
    const result=resolve('materials/'+parent+'.vmt',lookup,[...stack,file]);
    result.chain.unshift(dep);
    result.fields={...result.fields};
    result.complex ||= complex || Object.keys(fields).some(k=>!['include','insert','replace'].includes(k));
    for (const action of ['insert','replace']) {
        for (const [key,value] of Object.entries(fields[action]||{})) {
            if (typeof value!=='string') result.complex=true;
            else if (action==='insert' || Object.hasOwn(result.fields,key)) result.fields[key]=value;
        }
    }
    return result;
}

function texturePaths(fields) {
    return textures.flatMap(key=>{
        const value=fields[key];
        if (typeof value!=='string'||!value||value==='env_cubemap') return [];
        return [{key,path:'materials/'+value.replace(/^materials\//,'').replace(/\.vtf$/,'')+'.vtf'}];
    });
}

// Only material entries in the embedded BSP PAK are read. The names never
// become OS paths. Check the central directory and verify decompressed CRCs.
function embeddedFiles(zip,source) {
    const end=zip.lastIndexOf(Buffer.from('PK\x05\x06','latin1'));
    assert(end>=0 && end+22+zip.readUInt16LE(end+20)===zip.length);
    let p=zip.readUInt32LE(end+16);
    const result=new Map();
    for (let i=0;i<zip.readUInt16LE(end+10);i++) {
        assert.equal(zip.readUInt32LE(p),0x02014b50);
        const len=zip.readUInt16LE(p+28),name=zip.toString('utf8',p+46,p+46+len).toLowerCase().replaceAll('\\','/');
        const method=zip.readUInt16LE(p+10),crc=zip.readUInt32LE(p+16),size=zip.readUInt32LE(p+20);
        const expected=zip.readUInt32LE(p+24),offset=zip.readUInt32LE(p+42);
        p+=46+len+zip.readUInt16LE(p+30)+zip.readUInt16LE(p+32);
        assert(p<=end);
        if (!/^materials\/.*\.(?:vmt|vtf)$/.test(name)) continue;
        assert(!result.has(name) && [0,8].includes(method) && expected<=64*1024*1024,name);
        assert.equal(zip.readUInt32LE(offset),0x04034b50);
        const start=offset+30+zip.readUInt16LE(offset+26)+zip.readUInt16LE(offset+28);
        assert(start+size<=end);
        const data=zip.subarray(start,start+size);
        const bytes=method===0?data:inflateRawSync(data,{maxOutputLength:expected||1});
        assert.equal(bytes.length,expected);
        assert.equal(crc32(bytes),crc,name);
        result.set(name,record(source,name,bytes,crc));
    }
    assert.equal(p,end);
    return result;
}

function record(source,name,data,crc) {
    const r={source,crc:hex(crc)};
    if (name.endsWith('.vmt')) r.material=parseVmt(data);
    else if (data.length>=65 && data.toString('ascii',0,4)==='VTF\0')
        Object.assign(r,{width:data.readUInt16LE(16),height:data.readUInt16LE(18),mips:data[56],format:data.readUInt32LE(52)});
    return r;
}

function stock(wanted) {
    const result=new Map();
    for (const dir of folders) {
        const file=path.join(game,dir,'pak01_dir.vpk');
        indexVpk(file,wanted,{has:key=>result.has(key),set:(key,{data,crc})=>
            result.set(key,record(dir+'/pak01_dir.vpk',key,data,crc))});
    }
    return result;
}

// Rank likely visible surfaces from the checked-in quick cameras. Intersect
// convex BSP world faces only. Props, submodels, transparency and displaced
// geometry are not simulated, so this is not runtime coverage evidence.
const dot=(a,b)=>a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
function viewRays([x,y,z,pitch,yaw,roll]) {
    assert.equal(roll,0);
    const p=pitch*Math.PI/180,a=yaw*Math.PI/180;
    const forward=[Math.cos(p)*Math.cos(a),Math.cos(p)*Math.sin(a),-Math.sin(p)];
    const right=[Math.sin(a),-Math.cos(a),0],up=[Math.sin(p)*Math.cos(a),Math.sin(p)*Math.sin(a),Math.cos(p)];
    const rays=[];
    for (let j=-4;j<=4;j++) for (let i=-8;i<=8;i++)
        rays.push({dir:forward.map((v,k)=>v+(right[k]*i+up[k]*j)*.15),distance:Infinity});
    return {eye:[x,y,z+62],rays};
}

function hitFace(view,plane,vertices,row) {
    const distance=plane[3]-dot(plane,view.eye);
    if (distance>=0) return;
    const abs=plane.slice(0,3).map(Math.abs),axis=abs.indexOf(Math.max(...abs));
    const x=(axis+1)%3,y=(axis+2)%3;
    for (const ray of view.rays) {
        const denom=dot(plane,ray.dir);
        if (denom>=-1e-8) continue;
        const t=distance/denom;
        if (t<1 || t>=ray.distance) continue;
        const px=view.eye[x]+t*ray.dir[x],py=view.eye[y]+t*ray.dir[y];
        let pos=false,neg=false;
        for (let i=0;i<vertices.length;i++) {
            const a=vertices[i],b=vertices[(i+1)%vertices.length];
            const cross=(b[x]-a[x])*(py-a[y])-(b[y]-a[y])*(px-a[x]);
            pos ||= cross>1e-5;
            neg ||= cross< -1e-5;
            if (pos && neg) break;
        }
        if (pos===neg) continue;
        ray.distance=t;ray.row=row;
    }
}

function inspectMap(name,vmts,poses) {
    const filename=folders.map(d=>path.join(game,d,'maps',name+'.bsp')).find(f=>fs.existsSync(f));
    assert(filename,'Missing isolated map '+name);
    const bsp=fs.readFileSync(filename);
    assert.equal(bsp.toString('ascii',0,4),'VBSP');
    assert.equal(bsp.readUInt32LE(4),21);
    const lump=id=>{
        const p=12+16*id,begin=bsp.readUInt32LE(p),size=bsp.readUInt32LE(p+4);
        assert(begin+size<=bsp.length);
        const bytes=bsp.subarray(begin,begin+size);
        assert.notEqual(bytes.toString('ascii',0,4),'LZMA');
        return bytes;
    };
    const embedded=embeddedFiles(lump(40),'maps/'+name+'.bsp');
    const strings=lump(43),offsets=lump(44),entries=[];
    for (let p=0;p<offsets.length;p+=4) {
        const start=offsets.readUInt32LE(p),end=strings.indexOf(0,start);
        assert(end>start);
        entries.push('materials/'+strings.toString('utf8',start,end).trim().toLowerCase().replaceAll('\\','/')+'.vmt');
    }
    const refs=new Map();
    for (const file of new Set(entries)) {
        const resolved=resolve(file,k=>embedded.get(k)||vmts.get(k));
        const {root,shader,fields,chain,complex}=resolved;
        const world=['lightmappedgeneric','worldvertextransition'].includes(shader) && !root.startsWith('materials/tools/');
        refs.set(file,{file,root,shader,world,chain,complex,fields,inputs:world?texturePaths(fields):[],faces:0,area:0,hits:poses.map(()=>0)});
    }
    const models=lump(14),info=lump(6),data=lump(2),faces=lump(lump(7).length?7:58);
    const start=models.readUInt32LE(40),count=models.readUInt32LE(44);
    assert((start+count)*56<=faces.length);
    const planes=lump(1),vertices=lump(3),edges=lump(12),surfaceEdges=lump(13),views=poses.map(viewRays);
    for (let i=start;i<start+count;i++) {
        const p=i*56,ti=faces.readInt16LE(p+10);
        if (ti<0) continue;
        const td=info.readInt32LE(ti*72+68),id=data.readUInt32LE(td*32+12);
        const row=refs.get(entries[id]);
        row.faces++;
        row.area+=faces.readFloatLE(p+24);
        if (info.readUInt32LE(ti*72+64)&0x80) continue;
        const first=faces.readInt32LE(p+4),n=faces.readInt16LE(p+8);
        if (n<3) continue;
        const index=faces.readUInt16LE(p),sign=faces[p+2]?-1:1;
        const plane=[0,4,8,12].map(k=>sign*planes.readFloatLE(index*20+k));
        const points=[];
        for (let j=0;j<n;j++) {
            const se=surfaceEdges.readInt32LE(4*(first+j));
            const v=edges.readUInt16LE(4*Math.abs(se)+(se<0?2:0));
            points.push([0,4,8].map(k=>vertices.readFloatLE(12*v+k)));
        }
        for (const view of views) hitFace(view,plane,points,row);
    }
    for (const [i,view] of views.entries())
        for (const ray of view.rays) if (ray.row) ray.row.hits[i]++;
    return {name,sha256:sha(bsp),poses,embedded,refs:[...refs.values()]};
}

function classify(row,selected) {
    if (!row.world) return 'outside_world_scope';
    if (!row.faces) return 'no_world_faces';
    if (selected) return selected.match?(row.chain.length>1?'pack_patch':'pack_candidate'):'digest_mismatch';
    const f=row.fields;
    if (row.shader==='worldvertextransition' || f.$basetexture2) return 'terrain_blend';
    if (f.$decal || f.$translucent || f.$alphatest || f.$selfillum) return 'special_surface';
    if (row.complex || row.inputs.some(r=>r.missing)) return 'review_source';
    if (f.$ssbump) return 'ssbump';
    if (row.chain.length>1) return 'map_patch';
    if (f.$envmap || f.$envmapmask || f.$detail || f.$bumpmap) return 'preserve_channels';
    return 'needs_art_review';
}

function verify(root) {
    const local=path.join(root,'local');
    for (const dir of [root,local]) assert.equal(fs.realpathSync(dir),dir);
    const sources=json(path.join(root,'sources.json'));
    const {manifest}=sources;
    assert.equal(manifest,manifests[variant(sources)]);
    const kv=fs.readFileSync(path.join(local,'materials.kv'));
    assert.equal(sha(kv),manifest);
    const {imported,skipped}=json(path.join(local,'report.json'));
    assert.deepEqual(skipped,[]);
    assert.equal(imported.length,counts(sources).materials);
    assert.deepEqual(sources.sources.flatMap(s=>s.materials),imported.map(r=>r.material));
    assert.deepEqual(sources.excluded,excluded);
    const parsed=parseVmt(kv);
    assert(!parsed.complex && parsed.shader==='materials');
    const files=new Set();
    for (const {material,dependencies,values,maps:images} of imported) {
        assert.equal(sourceDigest(material,dependencies),values.source_digest);
        assert.deepEqual({...parsed.fields[material]},Object.fromEntries(Object.entries(values).map(([k,v])=>[k,String(v)])));
        for (const [key,file] of Object.entries(values)) {
            if (typeof file!=='string'||!file.endsWith('.dds')) continue;
            assert(/^[a-f0-9]{64}\.dds$/.test(file));
            assert.equal(images[key].sha256+'.dds',file);
            assert.equal(layout(fs.readFileSync(path.join(local,file)),key).sha256,images[key].sha256);
            files.add(file);
        }
    }
    assert.equal(files.size,counts(sources).files);
    return {sources,imported};
}

function scopeRows(imported,name) {
    const eligible=[],otherMaps=[];
    for (const row of imported) {
        if (!row.material.startsWith('maps/') || row.material.startsWith('maps/'+name+'/')) eligible.push(row);
        else otherMaps.push(row.material);
    }
    return {eligible,otherMaps};
}

function audit(root,print=console.log) {
    const {sources,imported}=verify(root);
    const vmts=stock({has:k=>k.endsWith('.vmt')});
    const script=fs.readFileSync(path.resolve(__dirname,'../tests/runtime/c1quick.txt'),'utf8');
    const sections=script.split(/^(?:map|changelevel) /m).slice(1);
    assert.deepEqual(sections.map(s=>s.split(/\s/)[0]),maps);
    const scenarios=maps.map((name,i)=>{
        const poses=[...sections[i].matchAll(/^setpos_exact (.+)\r?\nsetang_exact (.+)/gm)]
            .map(m=>(m[1]+' '+m[2]).trim().split(/\s+/).map(Number));
        assert(poses.length && poses.every(p=>p.length===6 && p.every(Number.isFinite)));
        return inspectMap(name,vmts,poses);
    });
    const wanted=new Set(imported.flatMap(r=>r.dependencies.map(d=>d.path)).filter(f=>f.endsWith('.vtf')));
    for (const scenario of scenarios) for (const row of scenario.refs) for (const input of row.inputs)
        if (!scenario.embedded.has(input.path)) wanted.add(input.path);
    const vtfs=stock(wanted);
    const roots=new Map();
    for (const scenario of scenarios) {
        const {name,refs,embedded}=scenario;
        const lookup=k=>embedded.get(k)||vmts.get(k)||vtfs.get(k);
        for (const row of refs.filter(r=>r.world)) {
            row.inputs=row.inputs.map(input=>({...input,...(lookup(input.path)||{missing:true})}));
            row.area=Math.round(row.area);
            const rootInfo=roots.get(row.root)||{root:row.root,shader:row.shader,maps:[],faces:0,area:0,variants:0};
            if (!rootInfo.maps.includes(name)) rootInfo.maps.push(name);
            rootInfo.faces+=row.faces;rootInfo.area+=row.area;rootInfo.variants++;
            roots.set(row.root,rootInfo);
        }
        const {eligible,otherMaps}=scopeRows(imported,name);
        const selected=eligible.map(({material,dependencies,values})=>{
            const actual=dependencies.map(({path:key})=>{
                const entry=lookup(key);
                return {path:key,source:entry?.source,crc:entry?.crc};
            });
            const match=actual.every(d=>d.crc)&&sourceDigest(material,actual)===values.source_digest;
            const ref=refs.find(r=>r.file===dependencies[0].path);
            if (material.startsWith('maps/')) {
                assert(ref?.world && ref.chain.length===2 && ref.faces>0,'Missing Patch '+material);
                assert.deepEqual(dependencies.map(d=>d.path),[...ref.chain,...ref.inputs].map(d=>d.path)
                    .concat('materials/'+ref.fields.$envmap+'.hdr.vtf'));
                ref.inputs.push({key:'$envmap_hdr',path:dependencies[5].path,...lookup(dependencies[5].path)});
            }
            return {material,match,dependencies:actual,direct:!!ref,faces:ref?.faces||0};
        });
        for (const row of refs) {
            row.reason=classify(row,selected.find(r=>'materials/'+r.material+'.vmt'===row.file));
            if (!row.world) continue;
            const item=roots.get(row.root);
            item.hits=(item.hits||0)+row.hits.reduce((sum,n)=>sum+n,0);
            item.reasons=[...new Set([...(item.reasons||[]),row.reason])];
        }
        delete scenario.embedded;
        scenario.selected=selected;
        const world=refs.filter(r=>r.world);
        assert(selected.every(r=>r.match),'Changed pack dependencies on '+name);
        assert(world.every(r=>r.inputs.every(i=>!i.missing && i.width && i.height)),name);
        const direct=world.filter(r=>r.reason==='pack_candidate'||r.reason==='pack_patch');
        const patches=direct.filter(r=>r.reason==='pack_patch');
        const faces=rows=>rows.reduce((n,r)=>n+r.faces,0);
        scenario.summary={refs:refs.length,variants:world.length,roots:new Set(world.map(r=>r.root)).size,
            faces:faces(world),direct:direct.length,directFaces:faces(direct),complex:world.filter(r=>r.complex).length};
        if (sources.tile) {
            scenario.otherMaps=otherMaps;
            Object.assign(scenario.summary,{eligible:eligible.length,otherMaps:otherMaps.length,
                patchVariants:patches.length,patchFaces:faces(patches),directRoots:new Set(direct.map(r=>r.root)).size});
            assert.equal(patches.length,({c1m3_mall:6,c1m4_atrium:18})[name]||0);
        }
        print(name,scenario.summary);
    }
    assert.equal(roots.size,301,'Review C1 stock denominator');
    for (const item of roots.values()) if (item.faces) item.reasons=item.reasons.filter(r=>r!=='no_world_faces');
    return {manifest:sources.manifest,sources,cameraScriptSha256:sha(script),
        roots:[...roots.values()].sort((a,b)=>b.hits-a.hits||b.area-a.area),scenarios};
}

function review(report) {
    const rows=[['root','map','variants','faces','area','camera_hits','reasons','base_vtf','source','crc32','size']];
    for (const item of report.roots) for (const scenario of report.scenarios) {
        const refs=scenario.refs.filter(r=>r.world && r.root===item.root);
        if (!refs.length) continue;
        const sum=f=>refs.reduce((n,r)=>n+f(r),0);
        const unique=values=>[...new Set(values)].join('|');
        const base=refs.flatMap(r=>r.inputs.filter(i=>i.key==='$basetexture'));
        rows.push([item.root,scenario.name,refs.length,sum(r=>r.faces),sum(r=>r.area),
            scenario.poses.map((_,i)=>sum(r=>r.hits[i])).join('|'),unique(refs.map(r=>r.reason)),
            unique(base.map(i=>i.path)),unique(base.map(i=>i.source)),unique(base.map(i=>i.crc)),
            unique(base.map(i=>i.width+'x'+i.height))]);
    }
    return rows.map(row=>row.map(v=>'"'+String(v).replaceAll('"','""')+'"').join(',')).join('\r\n')+'\r\n';
}

function options(flags) {
    const result={probeMode:'bsp'};
    if (flags.length===1 && flags[0]==='--fixed') result.probeMode='fixed';
    else for (let i=0;i<flags.length;i+=2) {
        const key=flags[i].slice(2);
        assert(['--tile','--surface','--survivor','--robe'].includes(flags[i]) && !Object.hasOwn(result,key) && flags[i+1],
            'Usage: node scripts/c1-materials.cjs run-name [--tile hdr01] [--surface soft-v2] [--survivor bc5-v1] [--robe cloth]');
        result[key]=flags[i+1];
    }
    variant(result);
    return result;
}

function survivorEvidence(log,bodies,rows) {
    const reviewed=require('./survivor-pbr.cjs').mapping();
    assert.deepEqual(bodies.map(({material,dependencies})=>({material,dependencies})),
        reviewed.map(({material,dependencies})=>({material,dependencies})));
    const drawn=rows.filter(r=>r.status==='drawn').map(r=>r.material);
    assert.equal(rows.length,4);
    assert(rows.every(r=>['bound','drawn'].includes(r.status)));
    assert(drawn.length>=3,'Expected at least three survivor body draws');
    // The model pipeline reports only the first skinned draw per pass.
    const passes=new Set();
    for (const line of log.split(/\r?\n/)) {
        if (!line.startsWith('DX11_PBR skinned=')) continue;
        const m=/^DX11_PBR skinned=(\S+) projector=([01]) instance_palette=[01] normal=1 ibl=([01])$/.exec(line);
        assert(m && drawn.includes(m[1]) && !(m[2]==='1' && m[3]==='1'),line);
        passes.add(m[2]);
    }
    assert(passes.has('0'),'Missing skinned survivor base draw');
    return {drawn,base:true,projector:passes.has('1')};
}

function checkBindings(log,imported,report) {
    const tiles=imported.filter(r=>r.material.startsWith('maps/'));
    const isBody=r=>r.material.startsWith('models/survivors/');
    const bodies=imported.filter(isBody);
    assert([0,24].includes(tiles.length));
    const expected=counts({tile:tiles.length,survivor:bodies.length});
    assert.equal(imported.length,expected.materials);
    assert.equal(report.selected,imported.length);
    assert.equal(report.uploads,expected.files);
    const regular=report.rows.filter(r=>!r.material.startsWith('maps/')&&!isBody(r));
    assert.equal(regular.length,27);
    for (const row of regular) assert.equal(row.status,'drawn',row.material);
    if (bodies.length) report.survivors=survivorEvidence(log,bodies,report.rows.filter(isBody));
    if (tiles.length) {
        report.verifiedPatches=require('./c1-tile.cjs').verifySources(log,tiles,report.rows);
    }
    if (tiles.length||bodies.length) report.boundOnly=report.rows.filter(r=>r.status==='bound').map(r=>r.material);
    return report;
}

function match(local,file) {
    const root=fs.realpathSync(local);
    const manifest=sha(fs.readFileSync(path.join(root,'materials.kv')));
    const key=Object.keys(manifests).find(k=>manifests[k]===manifest);
    assert(key,'Unreviewed C1 preview manifest');
    const {imported,skipped,revision}=json(path.join(root,'report.json'));
    assert.deepEqual(skipped,[]);
    assert.equal(revision,'c1quick01-'+key);
    const fields=parseVmt(fs.readFileSync(path.join(root,'materials.kv'))).fields;
    assert.deepEqual(imported.map(r=>r.material),Object.keys(fields).filter(k=>k!=='version'));
    for (const row of imported) {
        assert.deepEqual({...fields[row.material]},Object.fromEntries(Object.entries(row.values).map(([k,v])=>[k,String(v)])));
        assert.equal(row.values.source_digest,sourceDigest(row.material,row.dependencies));
    }
    const log=fs.readFileSync(file,'utf8');
    const report=require('./remix-evidence.cjs').inspect(log,root,imported,name=>fs.readFileSync(path.join(root,name)));
    return checkBindings(log,imported,report);
}

function main(run,...flags) {
    if (run==='--match') {
        assert.equal(flags.length,2,'Usage: node scripts/c1-materials.cjs --match local console.log');
        console.log(JSON.stringify(match(...flags),null,2));
        return;
    }
    assert(/^[a-z0-9][a-z0-9-]{0,35}$/.test(run||''),'Usage: node scripts/c1-materials.cjs run-name');
    assert.equal(fs.realpathSync(perf),perf);
    const root=path.join(perf,'c1-materials-'+run);
    if (!(flags.length===1 && flags[0]==='--audit')) {
        const config=options(flags);
        fs.mkdirSync(root);
        prepare(root,config);
    }
    const report=audit(root);
    write(path.join(root,'coverage.json'),report);
    fs.writeFileSync(path.join(root,'review.csv'),review(report),{flag:'wx'});
    console.log(root,report.roots.length,'world roots');
}
module.exports={select,audit,match,resolve,parseVmt,texturePaths,viewRays,hitFace,classify,main,review,inspectMap,stock,options,scopeRows,checkBindings};
if (require.main===module) main(...process.argv.slice(2));
