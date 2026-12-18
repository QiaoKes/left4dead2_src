'use strict';
// Compare archived logs and inspect only the VMTs observed in local addon packages.
const fs = require('node:fs');
const path = require('node:path');
const { indexVpk } = require('./vpk-index.cjs');
const norm = s => s.toLowerCase().replaceAll('\\', '/');
function proxies(text) {
    return new Set(Array.from(text.matchAll(/Material "([^"]+)"\s*:\s*proxy "([^"]+)" not found/gi),
        m => norm(m[1]) + ' | ' + m[2].toLowerCase()));
}
function audit(stock, client, opens, addons) {
    const a = proxies(stock), b = proxies(client);
    const missing = new Set(Array.from(client.matchAll(/RESOURCE_FAILURE file="([^"]+\.vtf)" source="<missing>"/gi), m => norm(m[1])));
    const packages = new Map();
    const root = fs.realpathSync(addons);
    for (const line of opens.split(/\r?\n/)) {
        const [,result,,request,source] = line.split('\t');
        if (result !== 'opened' || !source || !/\.vmt$/i.test(request)) continue;
        const match = norm(source).match(/^(.+\.vpk)\/(materials\/.+\.vmt)$/);
        if (!match || !match[1].startsWith(norm(root) + '/')) continue;
        const file = fs.realpathSync(match[1]);
        if (!norm(file).startsWith(norm(root) + '/')) continue;
        if (!packages.has(file)) packages.set(file, new Set());
        packages.get(file).add(match[2]);
    }
    const candidates = [];
    let materials = 0;
    for (const [file, wanted] of packages) {
        const index = new Map();
        indexVpk(file, wanted, index);
        materials += index.size;
        const refs = [];
        for (const [vmt, entry] of index) {
            const text = entry.data.toString().replace(/\/\/[^\n]*/g, '');
            for (const m of text.matchAll(/"?(\$[\w]+)"?\s+"([^"\r\n]+)"/g)) {
                const key = 'materials/' + norm(m[2]).replace(/\.vtf$/, '') + '.vtf';
                if (!missing.has(key)) continue;
                const alt = path.posix.join(path.posix.dirname(vmt), path.posix.basename(key));
                if (alt !== key) refs.push({vmt, parameter:m[1], missing:key, alt});
            }
        }
        if (!refs.length) continue;
        const textures = new Map();
        indexVpk(file, new Set(refs.flatMap(r => [r.missing, r.alt])), textures);
        for (const r of refs) {
            const data = textures.get(r.alt)?.data;
            if (!textures.has(r.missing) && data?.length >= 64 && data.toString('ascii',0,4) === 'VTF\0')
                candidates.push({package:path.relative(root,file), ...r, size:[data.readUInt16LE(16),data.readUInt16LE(18)]});
        }
    }
    return {shared:[...b].filter(k=>a.has(k)), clientOnly:[...b].filter(k=>!a.has(k)),
        stockOnly:[...a].filter(k=>!b.has(k)), packages:packages.size, materials, missing:missing.size, candidates};
}
if (require.main === module) {
    const [stock,client,opens,addons] = process.argv.slice(2);
    const read = f => fs.readFileSync(f,'utf8');
    console.log(JSON.stringify(audit(read(stock),read(client),read(opens),addons),null,2));
}
module.exports = { audit };
