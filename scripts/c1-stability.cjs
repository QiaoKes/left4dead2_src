'use strict';
// Analyse archived DX11 runs. Do not combine counters across processes or builds.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const { verifyCycle } = require('./c1-addon-evidence.cjs');

function summarize(log, stdout, stderr, exit, cycle) {
    assert.equal(exit.trim(),'0','Missing or unsuccessful client exit');
    assert.match(stdout,/ShaderAPI: connected shaderapidx11\.dll/);
    assert.match(stdout,/DX11: static uploads \d+ bytes, stream cache hits \d+/,'Missing renderer shutdown');
    const all = [log,stdout,stderr].join('\n');
    assert.doesNotMatch(all,/Unable to (?:apply decals to model|allocate decal mesh slots|project decal vertices|append decal geometry)|Invalid decal mesh vertex count/i,
        'StudioRender dropped a model decal');
    assert.doesNotMatch(all,/fatal error|out of memory|unhandled exception|DXGI_ERROR_DEVICE_(?:REMOVED|HUNG|RESET)|AN ERROR HAS OCCURR?ED|column = \(\d+\) : error |DX11: cannot upload texture/i);
    const lines = log.split(/\r?\n/).map(x=>x.trim());
    if (cycle) verifyCycle(log);
    else {
        const maps = ['c1m1_hotel','c1m2_streets','c1m3_mall','c1m4_atrium'];
        assert.deepEqual(lines.filter(x=>/^(Map: |C1_)/.test(x)),[...maps.flatMap(m=>['Map: '+m,'C1_'+m]),'C1_QUICK_END']);
    }
    const visits = [];
    let visit;
    for (const line of lines) {
        if (line.startsWith('Map: ')) {
            visit = {map:line.slice(5),samples:0,peakMiB:null,checkpointMiB:null,shots:0};
            visits.push(visit);
        }
        if (!visit) continue;
        const match = /^DX11: \d+ Present intervals .*local VRAM=(-?\d+) MiB/.exec(line);
        if (match && Number(match[1])>=0) {
            ++visit.samples;
            visit.lastMiB = Number(match[1]);
            visit.peakMiB = Math.max(visit.peakMiB ?? 0,visit.lastMiB);
        }
        if (/^(CYCLE_BEGIN_|C1_c1m)/.test(line)) {
            visit.marker = line;
            visit.checkpointMiB = visit.lastMiB ?? null;
        }
        if (/^Wrote 'screenshots\//.test(line)) ++visit.shots;
        // Stop attributing subsequent loading samples to the previous scene.
        if (/^(CYCLE_END_|C1_QUICK_END|---- Host_Changelevel)/.test(line)) visit = undefined;
    }
    const marked = visits.filter(v=>v.marker);
    assert.equal(marked.length,cycle ? 5 : 4,'Missing checkpoint');
    assert(marked.every(v=>v.shots>0),'Missing scene capture');
    const first = marked[0].checkpointMiB, last = marked.at(-1).checkpointMiB;
    const warnings = {};
    for (const [type,pattern] of Object.entries({
        errors:/^ERROR:/i, space:/^running out of space:/i, skippedDraws:/^DX11: skipped /,
        unsupported:/^DX11: skipping unsupported shader /,
        templateMembers:/^Couldn't find any entities named/, missingTemplates:/failed to find template/
    })) {
        const matches = all.split(/\r?\n/).filter(x=>pattern.test(x));
        if (matches.length) warnings[type] = {count:matches.length,example:matches[0]};
    }
    return {visits, sameStageDeltaMiB:cycle && first!==null && last!==null ? last-first : null,warnings};
}

function inspect(dir) {
    const cycle = fs.existsSync(path.join(dir,'cycle-exit.txt'));
    const read = name => fs.readFileSync(path.join(dir,name),'utf8');
    const base = cycle ? 'cycle' : 'game';
    const zip = cycle ? read('runtime.zip.sha256').trim() :
        read('hashes.csv').match(/^"SHA256","([a-f0-9]{64})","[^"]*[\\/]runtime\.zip"\r?$/im)?.[1];
    assert.match(zip ?? '',/^[a-f0-9]{64}$/i,'Missing recorded runtime ZIP digest');
    // Older cycles left their only log in the game directory. Never mask a broken archive.
    const cycleLog = fs.existsSync(path.join(dir,'cycle-console.log')) ? 'cycle-console.log' : 'Game Root/left4dead2/console.log';
    const summary = summarize(read(cycle ? cycleLog : 'console.log'),
        read(base+'.log'),read(base+'.err'),read(cycle ? 'cycle-exit.txt' : 'exit.txt'),cycle);
    return {zipSha256:zip.toLowerCase(), ...summary};
}
if (require.main===module) {
    assert(process.argv.length>2,'Pass a cycle installation or an archived preview run');
    console.log(JSON.stringify(process.argv.slice(2).map(dir=>({dir,...inspect(dir)})),null,2));
}
module.exports = {summarize,inspect};
