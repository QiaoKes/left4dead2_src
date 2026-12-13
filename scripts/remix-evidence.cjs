'use strict';

// Read-only, whole-session evidence. A draw can happen outside the recorded
// camera and says nothing about the quality or visibility of a screenshot.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const {createHash} = require('node:crypto');
const {layout,sourceDigest} = require('./import-pbr.cjs');

const canonical = name=>path.resolve(name).replaceAll('\\','/').toLowerCase();
const channels = ['albedo','normal','roughness','orm','detail'];

function inspect(log, root, imported, read) {
    const selected = new Map(), uploaded = new Set(), draws = new Map();
    const byName = new Map(imported.map(row=>[row.material,row]));
    assert.equal(byName.size,imported.length);
    for (const line of log.split(/\r?\n/)) {
        const dds = /^PBR_DDS name=__dds\/(\d+)\/([a-f0-9]{32}) size=(\d+)x(\d+) levels=(\d+) file=(.+)$/.exec(line);
        if (dds) {
            const [,index,md5,w,h,levels,file] = dds;
            if (canonical(path.dirname(file))!==canonical(root)) continue;
            const key = channels[index], name = path.basename(file);
            assert(key && /^[0-9a-f]{64}\.dds$/.test(name),'Unexpected pack texture: '+file);
            const data = read(name), info = layout(data,key);
            assert.equal(name,info.sha256+'.dds');
            assert.equal(md5,createHash('md5').update(data).digest('hex'));
            assert.deepEqual([+w,+h,+levels],[info.width,info.height,info.levels]);
            uploaded.add(key+'/'+name);
        }
        const binding = /^PBR_PACK material=(\S+) root=(.+) digest=(\S+)/.exec(line);
        if (binding && canonical(binding[2])===canonical(root)) {
            const [,name,,digest] = binding, row = byName.get(name);
            assert(row,'Unexpected material: '+name);
            assert.equal(digest,sourceDigest(name,row.dependencies),name);
            assert.equal(digest,row.values.source_digest,name);
            for (const channel of channels) {
                const file = row.values[channel];
                if (typeof file==='string') assert(uploaded.has(channel+'/'+file),'Missing upload: '+name+'/'+channel);
            }
            selected.set(name,row);
        }
        if (!line.startsWith('DX11_PBR draw=')) continue;
        const flags = Object.fromEntries(line.slice(9).trim().split(/\s+/).map(s=>s.split('=')));
        const row = selected.get(flags.draw);
        if (!row) continue;
        const {values:v,material:name} = row;
        const expected = {kind:name.startsWith('models/')?'model':'world',
            normal:+!!v.normal,bc5:+!!v.normal,orm:+!!v.orm,roughness_map:+(typeof v.roughness==='string')};
        for (const [key,value] of Object.entries(expected)) assert.equal(flags[key],String(value),name+'/'+key);
        for (const [key,value] of [['roughness',0.5],['metallic',0]]) {
            const n = typeof v[key]==='number' ? v[key] : value;
            assert(Math.abs(Number(flags[key])-n)<=0.00051,name+'/'+key);
        }
        assert(['0','1'].includes(flags.ibl),name+'/ibl');
        if (!draws.has(name)) draws.set(name,new Set());
        draws.get(name).add(+flags.ibl);
    }
    return {materials:imported.length,uploads:uploaded.size,selected:selected.size,drawn:draws.size,
        rows:imported.map(({material})=>({material,status:draws.has(material)?'drawn':selected.has(material)?'bound':'unseen',
            ibl:[...(draws.get(material)||[])].sort()}))};
}
if (require.main===module) {
    const [root,file]=process.argv.slice(2);
    assert(root && file,'Usage: node scripts/remix-evidence.cjs path/to/local path/to/console.log');
    const {imported,skipped}=JSON.parse(fs.readFileSync(path.join(root,'report.json')));
    assert.deepEqual(skipped,[]);
    const report=inspect(fs.readFileSync(file,'utf8'),root,imported,name=>fs.readFileSync(path.join(root,name)));
    console.log(JSON.stringify(report,null,2));
    if (!report.drawn) process.exitCode=1;
}
module.exports={inspect};
