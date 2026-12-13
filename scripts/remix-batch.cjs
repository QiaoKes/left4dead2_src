'use strict';

// Offline only. The reviewed manifest authorizes specific stock byte pairs,
// never a fuzzy material-name match or a whole USD layer.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const {createHash} = require('node:crypto');
const {execFileSync} = require('node:child_process');
const {build, overrides, layout, sourceDigest} = require('./import-pbr.cjs');
const {indexVpk} = require('./world-pbr.cjs');
const approved = require('./remix-reviewed.json');
const stock = require('./remix-stock.json');
const perf = path.resolve(__dirname, '../build/perf');
const revision = '723bfb0f129a76c2a916444cf6e56dc3e082d288';
const hq = ['hq_world.usda','hq_props.usda'];
const sha = data => createHash('sha256').update(data).digest('hex');
const write = (file, data) => fs.writeFileSync(file, JSON.stringify(data,null,2)+'\n');

function dependencies(review, match, entries) {
    const {material, hash, vmt, vtf, extra} = review;
    const base = 'materials/'+material;
    assert.equal(match.hash, hash);
    assert.equal(match.method, 'xxh3_64');
    assert.equal(match.mip, 0);
    assert.equal(match.vtf, review.base || base+'.vtf');
    assert.equal(match.crc, vtf);
    assert.deepEqual(match.baseReferences, [base+'.vmt']);
    assert.deepEqual(match.otherReferences, []);
    return [{path:base+'.vmt', crc:vmt},{path:match.vtf, crc:vtf},...extra].map(item => {
        const entry = entries.get(item.path);
        assert(entry && path.basename(path.dirname(entry.source)) === 'left4dead2' &&
            /^pak01_(?:dir|\d{3})\.vpk$/.test(path.basename(entry.source)), 'Unexpected source: '+item.path);
        assert.equal(entry.crc.toString(16).padStart(8,'0'), item.crc, 'Changed stock bytes: '+item.path);
        return {...item,source:'left4dead2/pak01_dir.vpk'};
    });
}

function parseLooks(layer, text) {
    // The second scope in hq_props is a referenced cart mesh. Its Looks
    // must not be promoted to a global material override.
    if (layer === 'hq_props.usda') {
        const parts = text.split(/^    over "meshes"\s*$/m);
        assert.equal(parts.length, 2);
        text = parts[0]+'}';
    }
    return overrides(text);
}

function channels(hash, entry, inputs) {
    const fields = {...entry.fields};
    const fallback = {};
    for (const row of inputs) {
        assert.equal(row.prim, 'RootNode/Looks/mat_'+hash+'/Shader');
        if (!hq.includes(row.layer)) {
            // These lower-layer constants apply only when the corresponding
            // texture is absent. Preserve the exact values in the audit.
            assert(row.layer === 'comp_world.usda' &&
                ['reflection_roughness_constant','metallic_constant'].includes(row.field),
                'Unsupported composition: '+row.layer+'/'+row.field);
            assert(!Object.hasOwn(fallback,row.field) && +row.value >= 0 && +row.value <= 1);
            fallback[row.field] = row.value;
        }
    }
    let metal;
    for (const issue of entry.issues) {
        const m = /^unsupported: asset inputs:metallic_texture = @\.\/(assets\/[\w./-]+\.dds)@(?: \()?$/.exec(issue);
        if (m && !metal) { metal = m[1]; continue; }
        if (hash === '4864F3ADD24E2483' &&
            /^unsupported: (?:float inputs:displace_(?:in|out) = 0|asset inputs:height_texture = @@)(?: \()?$/.test(issue)) continue;
        throw Error(issue);
    }
    assert(fields.albedo && typeof fields.roughness === 'string');
    if (Object.hasOwn(fallback,'metallic_constant')) assert(metal);
    if (metal) assert.equal(fields.metallic,undefined);
    if (fields.fallback !== undefined) {
        assert(!Object.hasOwn(fallback,'reflection_roughness_constant'));
        fallback.reflection_roughness_constant = fields.fallback;
        delete fields.fallback;
    }
    for (const key of Object.keys(fields)) {
        if (typeof fields[key] === 'string') fields[key] = fields[key].replace(/^\.\//,'');
    }
    return {fields,metal,fallback};
}

function stockChannels(hash, entry) {
    assert.deepEqual(entry.issues,[]);
    const {normal,roughness,fallback,metallic} = entry.fields;
    if (hash==='74A8BBCD43CF5A86') {
        assert.deepEqual(Object.keys(entry.fields).sort(),['normal','roughness']);
        return {normal:normal.replace(/^\.\//,''),roughness:roughness.replace(/^\.\//,'')};
    }
    assert(Object.keys(entry.fields).every(k=>k==='fallback' || k==='metallic'));
    assert(Number.isFinite(fallback) && fallback>=0 && fallback<=1);
    if (metallic!==undefined) assert(Number.isFinite(metallic) && metallic>=0 && metallic<=1);
    return {roughness:fallback,...(metallic===undefined ? {} : {metallic})};
}

function deferred(layers, inputs, match) {
    if (layers.includes('comp_water.usda')) return match.vmt ? 'animated_water' : 'flow_map';
    if (layers.includes('comp_infected_common.usda')) return 'infected_shader';
    if (layers.includes('comp_effects.usda')) return 'effect_alpha';
    if (layers.some(l => l.includes('light') || l.includes('emissive'))) return 'emission';
    if (inputs.some(r=>r.prim.includes('/meshes/'))) return 'mesh_local';
    if (inputs.some(r=>r.field==='transmittance_texture')) return 'glass';
    if (!match.baseReferences?.length) return 'secondary_base';
    if (match.baseReferences.length>1) return 'shared_base';
    if (/^materials\/(decals|overlays)\//.test(match.vtf)) return 'decal';
    if (inputs.some(r=>r.field==='height_texture')) return 'displacement_ssbump';
    if (match.hash==='48126AC2554C9ADB') return 'ssbump';
    if (match.hash==='3D73A32D791FA5CE') return 'alpha_fence';
    if (match.hash==='9826066B43969A2F') return 'material_proxies';
    if (match.hash==='82D3A3A03AB63E09') return 'base_alpha_mask';
    if (['7F855EC2C18ED7DD','9A7F1088CE98B555','AECAEB65F534CD4E','E0D82A95A3BB0535'].includes(match.hash))
        return 'reflection_mask';
    return 'needs_review';
}

// A shared DDS may be used by several packs, or by a deferred shader as
// well. Preserve the outcome for each authored reference, including ORM
// channel routing, instead of inferring coverage from the file name.
function traceReference(ref, rows, tasks) {
    const {layer,line,prim,hash,field,target} = ref;
    const origin = {layer,line,prim,hash,field};
    if (!hash) return {...origin,reason:'named_node'};
    const row = rows.find(r=>r.hash===hash);
    assert(row && row.authored.some(a=>a.layer===layer && a.line===line && a.prim===prim && a.field===field),
        'Unknown DDS assignment: '+layer+':'+line);
    if (row.status==='deferred') {
        assert(row.reason && row.reason!=='needs_review','Unclassified material: '+hash);
        return {...origin,reason:row.reason};
    }
    const pack = row.status==='stock_overlay' ? 'stock/local' : 'local';
    const task = tasks.find(t=>t.hash===hash);
    const key = {diffuse_texture:'albedo',normalmap_texture:'normal',
        reflectionroughness_texture:'roughness',metallic_texture:'metal'}[field];
    const orm = task && (key==='metal' || key==='roughness');
    assert(key && target===(orm ? task[key] : row.fields[key]),'Wrong source channel: '+target);
    const channel = orm ? 'orm' : key;
    assert(row.values[channel]?.endsWith('.dds'),'Missing output: '+target);
    return {...origin,pack,material:row.material,channel,component:orm ? (key==='metal'?'B':'G') : undefined,
        output:row.values[channel]};
}

function convertNormals(source,run,python,rows,floor=false) {
    const unique = new Map();
    for (const {hash,fields:{normal}} of rows) {
        if (!normal || unique.has(normal)) continue;
        assert(normal.endsWith('_normal_dx_OTH_Normal.n.rtex.dds'),'Unreviewed normal encoding: '+normal);
        unique.set(normal,{hash,normal});
    }
    const tasks = [...unique.values()];
    assert(tasks.length);
    write(path.join(source,'normal.json'),tasks);
    execFileSync(python,[path.join(__dirname,'remix-normal.py'),run,...(floor?['floor']:[])],{stdio:'inherit'});
    const report = JSON.parse(fs.readFileSync(path.join(source,'normal-report.json')));
    assert.equal(report.length,tasks.length);
    const result = new Map();
    for (const [i,{sha256,inputSha256,rmseDegreesByMip,...task}] of report.entries()) {
        assert.deepEqual(task,tasks[i]);
        const file = task.hash+'-normal.dds';
        const input = layout(fs.readFileSync(path.join(source,task.normal)),'normal');
        const output = layout(fs.readFileSync(path.join(source,file)),'normal');
        assert.equal(input.sha256,inputSha256);
        assert.deepEqual(output,{...input,sha256});
        assert.equal(rmseDegreesByMip.length,input.levels);
        assert(rmseDegreesByMip.every(n=>Number.isFinite(n) && n>=0 && n<=5));
        result.set(task.normal,{file,sha256});
    }
    return result;
}

function prepare(run, python) {
    const reviews = [...approved,...stock];
    assert(/^[a-z0-9][a-z0-9-]{0,35}$/.test(run||'') && python, 'Usage: node scripts/remix-batch.cjs run-name python');
    assert.equal(fs.realpathSync(perf),perf);
    const audit = JSON.parse(fs.readFileSync(path.join(perf,'remix-all-audit.json')));
    assert.equal(audit.revision, revision);
    for (const key of ['unmatched','ambiguous','unusedDDS','missingDDS']) assert.deepEqual(audit[key],[]);
    assert.equal(audit.matches.length,86);
    assert.equal(new Set(audit.matches.map(r=>r.hash)).size,86);
    assert.equal(Object.keys(audit.dds).length,111);
    assert.equal(new Set(reviews.map(r=>r.hash)).size,reviews.length);
    assert.equal(new Set(reviews.map(r=>r.material)).size,reviews.length);
    for (const row of reviews) assert(audit.targets[row.hash], 'Missing reviewed ID: '+row.hash);
    const root = path.join(perf,'remix-batch-'+run);
    fs.mkdirSync(root);
    const source = path.join(root,'source');
    fs.mkdirSync(source);
    const git = (...args) => execFileSync('git',['-C',path.join(perf,'references/l4d2-rtx-base-mod'),...args],
        {maxBuffer:64*1024*1024});
    const copy = file => {
        assert(/^[\w./-]+$/.test(file) && !file.startsWith('/') && !file.includes('..'));
        const data = git('show',revision+':mods/l4d2rtx/'+file);
        const blob = createHash('sha1').update('blob '+data.length+'\0').update(data).digest('hex');
        assert.equal(blob,audit.blobs[file]);
        const dest = path.join(source,file);
        fs.mkdirSync(path.dirname(dest),{recursive:true});
        fs.writeFileSync(dest,data);
        return data;
    };
    const parsed = new Map(hq.map(layer=>[layer,parseLooks(layer,copy(layer).toString('utf8'))]));
    // Other materials in comp_world reference external shaders. Parse only
    // reviewed overrides with the same strict grammar as the HQ layers.
    const comp = copy('comp_world.usda').toString('utf8').replaceAll('\r','');
    const inputs = Object.entries(audit.layers).flatMap(([layer,l])=>l.inputs.map(i=>({layer,...i})));
    assert.equal(inputs.length,466);
    const entries = new Map();
    const wanted = new Set(reviews.flatMap(r=>['materials/'+r.material+'.vmt',r.base || 'materials/'+r.material+'.vtf',...r.extra.map(x=>x.path)]));
    for (const dir of ['update','left4dead2_dlc3','left4dead2_dlc2','left4dead2_dlc1','left4dead2'])
        indexVpk(path.resolve(perf,'../windows/x64/release/game',dir,'pak01_dir.vpk'),wanted,entries);
    const rows = audit.matches.map(match=>{
        const hash = match.hash, layers = audit.targets[hash], authored = inputs.filter(i=>i.hash===hash);
        const row = {hash, layers, stock:match.vtf||match.vmt, authored, status:'deferred'};
        const review = reviews.find(r=>r.hash===hash);
        if (!review) return {...row,reason:deferred(layers,authored,match)};
        if (review.base) {
            const id = 'mat_'+hash;
            const world = hash==='74A8BBCD43CF5A86';
            assert.deepEqual(layers,[world?'hq_world.usda':'comp_world.usda']);
            let entry;
            if (world) entry=parsed.get(layers[0]).get(id);
            else {
                const block=comp.split('        over "'+id+'"\n');
                assert.equal(block.length,2);
                const end=block[1].indexOf('\n        }\n');
                assert(end>=0);
                entry=overrides('#usda 1.0\nover "RootNode"\n{\nover "Looks"\n{\nover "'+id+'"\n'+
                    block[1].slice(0,end)+'\n}\n}\n}').get(id);
            }
            return {...row,status:'stock_queued',originalAlbedo:true,material:review.material,
                dependencies:dependencies(review,match,entries),fields:stockChannels(hash,entry)};
        }
        const global = layers.filter(l=>hq.includes(l));
        assert.equal(global.length,1);
        const entry = parsed.get(global[0]).get('mat_'+hash);
        const data = channels(hash,entry,authored);
        Object.assign(row,data,{material:review.material,dependencies:dependencies(review,match,entries)});
        return {...row,status:'queued'};
    }).sort((a,b)=>a.hash.localeCompare(b.hash));
    const queued = rows.filter(r=>r.status==='queued');
    const assets = new Map();
    const active = rows.filter(r=>r.status==='queued' || r.status==='stock_queued');
    for (const row of active) {
        for (const name of [...Object.values(row.fields),row.metal].filter(x=>typeof x==='string')) {
            assert(audit.uses[name]?.some(ref=>ref.hash===row.hash), 'Not a direct input: '+name);
            if (!assets.has(name)) assets.set(name,sha(copy(name)));
        }
    }
    const normals = convertNormals(source,run,python,active);
    const mapped = fields=>fields.normal ? {...fields,normal:normals.get(fields.normal).file} : fields;
    const tasks = queued.filter(r=>r.metal).map(r=>({hash:r.hash,roughness:r.fields.roughness,metal:r.metal}));
    const converted = new Map();
    if (tasks.length) {
        write(path.join(source,'orm.json'),tasks);
        execFileSync(python,[path.join(__dirname,'remix-orm.py'),run],{stdio:'inherit'});
        const results = JSON.parse(fs.readFileSync(path.join(source,'orm-report.json')));
        assert.equal(results.length,tasks.length);
        for (const [i,{sha256,rmse8ByMip,...task}] of results.entries()) {
            assert.deepEqual(task,tasks[i]);
            assert.equal(rmse8ByMip.length,layout(fs.readFileSync(path.join(source,task.roughness)),'roughness').levels);
            assert(rmse8ByMip.every(rgb=>rgb.length===3 && rgb.every(n=>Number.isFinite(n) && n>=0 && n<=10)));
            converted.set(task.hash,sha256);
        }
        for (const row of queued.filter(r=>r.metal)) {
            row.fields.orm = row.hash+'.dds';
            delete row.fields.roughness;
        }
    }
    const mapping = {revision,materials:queued.map(({material,dependencies,fields})=>({material,dependencies,fields:mapped(fields)}))};
    write(path.join(source,'mapping.json'),mapping);
    const staging = path.join(root,'staging');
    const report = build(source,mapping,staging);
    assert.deepEqual(report.skipped,[]);
    assert.equal(report.imported.length,queued.length);
    for (const row of queued) {
        const item = report.imported.find(i=>i.material===row.material);
        for (const [key,info] of Object.entries(item.maps)) {
            const bytes = fs.readFileSync(path.join(staging,item.values[key]));
            assert.equal(layout(bytes,key).sha256,info.sha256);
            assert.equal(info.sha256,key==='orm' ? converted.get(row.hash) :
                key==='normal' ? normals.get(row.fields.normal).sha256 : assets.get(info.file));
        }
        row.values = item.values;
        row.status = 'imported';
    }
    // Keep original VTF reuse separately mountable for A/B testing. The
    // absence of a diffuse DDS never opts a material into this mode.
    const candidates = rows.filter(row=>row.originalAlbedo).map(row=>{
        const vtf = entries.get(row.stock).data;
        assert.equal(vtf.toString('ascii',0,4),'VTF\0');
        assert.equal(vtf.readUInt32LE(20),0);
        assert.equal(vtf.readUInt16LE(24),1);
        assert.equal(vtf.readUInt32LE(52),13);
        assert.equal(vtf.readUInt16LE(63),1);
        const expected = Object.fromEntries(Object.entries(row.fields).map(([key,value])=>{
            if (typeof value!=='string') return [key,value];
            assert(audit.uses[value]?.some(ref=>ref.hash===row.hash));
            assert(assets.has(value), 'Unvalidated stock overlay: '+value);
            return [key,key==='normal' ? normals.get(value) : {file:value,sha256:assets.get(value)}];
        }));
        return {hash:row.hash,material:row.material,baseTexture:row.stock,dependencies:row.dependencies,
            source_digest:sourceDigest(row.material,row.dependencies),width:vtf.readUInt16LE(16),
            height:vtf.readUInt16LE(18),mips:vtf[56],fields:expected};
    });
    write(path.join(root,'stock-candidates.json'),{revision,candidates});
    const stockRoot = path.join(root,'stock');
    fs.mkdirSync(stockRoot);
    const stockMap = {revision,materials:rows.filter(r=>r.originalAlbedo).map(({material,dependencies,fields})=>
        ({material,dependencies,fields:{original_albedo:1,...mapped(fields)}}))};
    write(path.join(source,'stock-mapping.json'),stockMap);
    const stockStaging = path.join(stockRoot,'staging');
    const overlays = build(source,stockMap,stockStaging);
    assert.deepEqual(overlays.skipped,[]);
    assert.equal(overlays.imported.length,stock.length);
    for (const item of overlays.imported) {
        const row = rows.find(r=>r.material===item.material);
        const candidate = candidates.find(r=>r.hash===row.hash);
        assert.equal(item.values.source_digest,candidate.source_digest);
        assert.equal(item.values.original_albedo,1);
        assert(!Object.hasOwn(item.values,'albedo'));
        for (const [channel,info] of Object.entries(item.maps)) {
            const bytes = fs.readFileSync(path.join(stockStaging,item.values[channel]));
            assert.equal(layout(bytes,channel).sha256,candidate.fields[channel].sha256);
        }
        row.status = 'stock_overlay';
        row.values = item.values;
    }
    const dds = Object.keys(audit.dds).map(file=>{
        const refs = audit.uses[file];
        const users = [...new Set(refs.map(r=>r.hash).filter(Boolean))];
        const references = refs.map(ref=>{
            assert.equal(ref.target,file);
            return traceReference(ref,rows,tasks);
        });
        const reasons = [...new Set(references.map(r=>r.reason).filter(Boolean))];
        assert.equal(references.some(r=>r.output),assets.has(file),'Unaccounted DDS: '+file);
        const status = !assets.has(file) ? 'deferred' : normals.has(file) ? 'normal_input' : refs.some(r=>tasks.some(t=>
            t.hash===r.hash && [t.metal,t.roughness].includes(file))) ? 'orm_input' : 'copied';
        return {file,blob:audit.blobs[file],status,users,reasons,references,sha256:assets.get(file)};
    });
    const localInputs=inputs.filter(r=>!r.hash);
    assert.equal(rows.reduce((n,r)=>n+r.authored.length,localInputs.length),inputs.length);
    assert(dds.every(r=>r.status!=='deferred' || r.reasons.length));
    assert(rows.every(r=>r.status==='deferred' ? r.reason && r.reason!=='needs_review' :
        ['imported','stock_overlay'].includes(r.status)));
    const refs = dds.flatMap(r=>r.references);
    assert.equal(refs.length,136);
    assert.equal(new Set(refs.map(r=>r.layer+':'+r.line)).size,refs.length);
    assert.equal(candidates.length,stock.length);
    write(path.join(root,'inventory.json'),{revision,rows,dds,localInputs});
    fs.renameSync(stockStaging,path.join(stockRoot,'local'));
    fs.renameSync(staging,path.join(root,'local'));
    const count = list=>Object.fromEntries(Object.entries(Object.groupBy(list,r=>r.status)).map(([k,v])=>[k,v.length]));
    console.log(root, count(rows), count(dds));
    return {rows,dds};
}
if (require.main===module) prepare(process.argv[2],process.argv[3]);
module.exports = {dependencies,parseLooks,channels,stockChannels,deferred,traceReference,convertNormals,prepare};
