'use strict';
// Compare source blobs, including uncommitted local edits, without changing the worktree.
const {execFileSync} = require('node:child_process');
const fs = require('node:fs');
const path = require('node:path');
const root = path.resolve(__dirname, '..');
const cache = path.join(root, 'build/ui-reference.git');
const base = 'c6e36f88f0ce10ee115451060d56d3efe0b46c82';
const refs = {
    woa: ['stephen-cusi/left4dead2_src', 'port/woa-arm64'],
    mac: ['smounives/l4d2_mac-port', 'Mac-Port']
};
const dirs = ['src/gameui','src/vgui2','src/vguimatsurface'];
function git(cwd, args, input) {
    return execFileSync('git',args,{cwd, input, encoding:'utf8', maxBuffer:32*1024*1024}).trimEnd();
}
if (!fs.existsSync(cache)) git(root,['clone','--bare','--local','--shared','.',cache]);
const versions = {base, local:git(root,['rev-parse','HEAD'])};
for (const [ref,[repo,branch]] of Object.entries(refs)) {
    if (!process.argv.includes('--offline'))
        git(cache,['fetch','--no-tags','https://github.com/'+repo+'.git',branch+':refs/heads/'+ref]);
    versions[ref] = git(cache,['rev-parse',ref]);
    git(cache,['merge-base','--is-ancestor',base,versions[ref]]);
}
function tree(ref) {
    const map = new Map();
    for (const line of git(cache,['ls-tree','-r',ref,'--',...dirs]).split('\n')) {
        const [meta,file] = line.split('\t');
        if (/\.(cpp|c|h|hpp|inl)$/i.test(file)) map.set(file,meta.split(' ')[2]);
    }
    return map;
}
const files = git(root,['ls-files','-co','--exclude-standard','--',...dirs]).split('\n')
    .filter(f => /\.(cpp|c|h|hpp|inl)$/i.test(f) && fs.existsSync(path.join(root,f)));
const hashes = git(root,['hash-object','--stdin-paths'],files.join('\n')+'\n').split('\n');
const local = new Map(files.map((f,i)=>[f,hashes[i]]));
const original = tree(base), woa = tree(versions.woa), mac = tree(versions.mac);
const rows = [];
for (const file of [...new Set([...original.keys(),...woa.keys(),...mac.keys(),...local.keys()])].sort()) {
    const b = original.get(file), l = local.get(file), w = woa.get(file), m = mac.get(file);
    if (l === b && w === b && m === b) continue;
    const status = h => h === b ? 'unchanged' : !h ? 'deleted' : !b ? 'added' : 'modified';
    rows.push({file,local:status(l),woa:status(w),mac:status(m),
        review:(w !== b && w !== l) || (m !== b && m !== l),
        agreement:w === m && w !== b && w !== l, localBlob:l ?? null});
}
console.log(JSON.stringify({versions,dirs,review:rows.filter(r=>r.review).length,
    agreement:rows.filter(r=>r.agreement).length,rows},null,2));
