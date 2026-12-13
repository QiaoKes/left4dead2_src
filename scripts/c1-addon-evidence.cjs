'use strict';
// Verify the fresh reads caused by each explicit reload, not earlier map caches.
const fs = require('node:fs');
const assert = require('node:assert/strict');

function verifyCycle(log) {
    const lines = log.replaceAll('\\', '/').split(/\r?\n/).map(line => line.trim());
    const stages = ['INITIAL','REVERSE','RETURN','DISABLE','RESTORE'];
    const events = stages.flatMap(stage => [
        ...(stage === 'INITIAL' ? [] : stage === 'RETURN' ? ['CYCLE_HOTEL','Map: c1m1_hotel'] : ['CYCLE_REQUEST_'+stage]),
        'Map: c1m2_streets','CYCLE_BEGIN_'+stage,'CYCLE_END_'+stage]);
    assert.deepEqual(lines.filter(x => /^(Map: |CYCLE_)/.test(x)), [...events,'CYCLE_COMPLETE']);
    const results = [];
    for (const stage of stages) {
        const block = lines.slice(lines.indexOf('CYCLE_BEGIN_'+stage)+1,lines.indexOf('CYCLE_END_'+stage));
        const reverse = stage === 'REVERSE' || stage === 'RETURN';
        const stock = stage === 'DISABLE';
        const order = stock ? [] : reverse ? ['manual.vpk','workshop/123.vpk'] : ['workshop/123.vpk','manual.vpk'];
        const mounts = block.map(x => x.match(/^.+\/cycle-source\/addons\/(.+\.vpk)$/i)?.[1]).filter(Boolean);
        assert.deepEqual(mounts,order,stage+' mounted order');
        const winner = stock ? 'left4dead2/pak01_dir.vpk' : 'addons/'+order[0];
        const crc = stock ? '46e86153' : reverse ? 'd5feec4f' : 'ebf145f5';
        const vmt = stock ? 'left4dead2/pak01_dir.vpk crc=97665a7e' : 'addons/manual.vpk crc=e8ad41f7';
        const materials = block.filter(x => x.startsWith('PBR_SOURCE path=materials/concrete/concrete_floor_02.vmt '));
        assert(materials.length && materials.every(x => x.endsWith(' source='+vmt)),stage+' VMT source or CRC');
        const sources = block.filter(x => x.startsWith('PBR_SOURCE path=materials/concrete/concrete_floor_02.vtf '));
        assert(sources.length && sources.every(x => x.endsWith(' source='+winner+' crc='+crc)),stage+' VTF source or CRC');
        const reads = block.filter(x => x.startsWith('VPK_SOURCE file=materials/concrete/concrete_floor_02.vtf winner='));
        assert(reads.length && reads.every(x => x.toLowerCase().endsWith('/'+winner+'"')),stage+' VPK winner');
        const decisions = block.filter(x => x.startsWith('PBR_PACK material=concrete/concrete_floor_02 '));
        const expected = stock ? ' digest=crc32:ba497290' : ' reason=source_mismatch';
        assert(decisions.length && decisions.every(x => x.endsWith(expected)),stage+' PBR decision');
        const digest = 'crc32:' + (stock ? 'ba497290' : reverse ? 'a6094c9b' : '22f2a58a');
        const digests = block.filter(x => x.startsWith('PBR_DIGEST material=concrete/concrete_floor_02 '));
        assert(digests.length && digests.every(x => x.endsWith(' digest='+digest)),stage+' digest');
        const camera = block.find(x => x.startsWith('setpos '))?.replace(';setang','').split(/\s+/).slice(1).map(Number);
        assert(camera?.length === 6 && [2300,4760,526,37,115,0].every((v,i)=>Math.abs(camera[i]-v)<0.1),stage+' camera');
        assert(block.some(x => x.startsWith("Wrote 'screenshots/cycle_"+stage+".jpg'")),stage+' screenshot');
        results.push({stage,winner,crc,digest,reads:reads.length});
    }
    return results;
}
if (require.main === module) console.log(JSON.stringify(verifyCycle(fs.readFileSync(process.argv[2],'utf8')),null,2));
module.exports = {verifyCycle};
