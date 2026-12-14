'use strict';
const { test } = require('node:test');
const assert = require('node:assert/strict');
const { verifyCycle } = require('../../scripts/c1-addon-evidence.cjs');
const { inspect } = require('../../scripts/c1-stability.cjs');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');

function sample() {
    const log = [];
    const name = 'concrete/concrete_floor_02';
    for (const stage of ['INITIAL','REVERSE','RETURN','DISABLE','RESTORE']) {
        if (stage === 'RETURN') log.push('CYCLE_HOTEL','Map: c1m1_hotel');
        else if (stage !== 'INITIAL') log.push('CYCLE_REQUEST_'+stage);
        log.push('Map: c1m2_streets','CYCLE_BEGIN_'+stage);
        const stock = stage === 'DISABLE';
        const manual = stage === 'REVERSE' || stage === 'RETURN';
        const addons = ['workshop/123.vpk','manual.vpk'];
        if (manual) addons.reverse();
        if (!stock) for (const file of addons) log.push('D:/cycle-source/addons/'+file);
        const path = stock ? 'left4dead2/pak01_dir.vpk' : 'addons/'+addons[0];
        const crc = stock ? '46e86153' : manual ? 'd5feec4f' : 'ebf145f5';
        const digest = stock ? 'ba497290' : manual ? 'a6094c9b' : '22f2a58a';
        log.push('PBR_SOURCE path=materials/'+name+'.vmt source='+(stock ? path+' crc=97665a7e' : 'addons/manual.vpk crc=e8ad41f7'),
            'VPK_SOURCE file=materials/'+name+'.vtf winner="D:/cycle-source/'+path+'"',
            'PBR_SOURCE path=materials/'+name+'.vtf source='+path+' crc='+crc,
            'PBR_DIGEST material='+name+' digest=crc32:'+digest,
            'PBR_PACK material='+name+' root=D:/local '+(stock ? 'digest=crc32:ba497290' : 'reason=source_mismatch'),
            'setpos 2300 4760 526;setang 36.996 115 0',"Wrote 'screenshots/cycle_"+stage+".jpg': ok",'CYCLE_END_'+stage);
    }
    return [...log,'CYCLE_COMPLETE'].join(' \r\n');
}

test('C1 cycle accepts five fresh reads and the hotel round trip', () => {
    assert.equal(verifyCycle(sample().replaceAll('/','\\')).length,5);
});

test('stability prefers the archived cycle over later game logs and still reads legacy cycles', t => {
    const dir = fs.mkdtempSync(path.join(os.tmpdir(),'c1-cycle-'));
    t.after(()=>fs.rmSync(dir,{recursive:true,force:true}));
    const write = (file,data)=>fs.writeFileSync(path.join(dir,file),data);
    const live = 'Game Root/left4dead2/console.log';
    fs.mkdirSync(path.dirname(path.join(dir,live)),{recursive:true});
    write('cycle-exit.txt','0');
    write('runtime.zip.sha256','a'.repeat(64));
    write('cycle.log','ShaderAPI: connected shaderapidx11.dll\nDX11: static uploads 20 bytes, stream cache hits 10');
    write('cycle.err','');
    write(live,sample());
    assert.equal(inspect(dir).visits.length,6);
    write('cycle-console.log','fatal error');
    assert.throws(()=>inspect(dir),/fatal error/);
    write('cycle-console.log',sample());
    write(live,'fatal error');
    assert.equal(inspect(dir).visits.length,6);
});

test('C1 cycle rejects missing transitions, stale sources and wrong decisions', () => {
    const log = sample();
    for (const [from,to] of [
        ['Map: c1m1_hotel',''], ['CYCLE_END_RETURN','CYCLE_END_REVERSE'],
        ['CYCLE_COMPLETE',''], ['addons/workshop/123.vpk','addons/manual.vpk'],
        ['winner="D:/cycle-source/addons/manual.vpk"','winner="D:/cycle-source/addons/workshop/123.vpk"'],
        ['e8ad41f7','97665a7e'], ['46e86153','d5feec4f'], ['a6094c9b','22f2a58a'],
        ['reason=source_mismatch','digest=crc32:ba497290'], ['setpos 2300','setpos 2100'], ['cycle_DISABLE.jpg','other.jpg']
    ]) {
        assert(log.includes(from),from);
        assert.throws(()=>verifyCycle(log.replace(from,to)),from);
    }
});
