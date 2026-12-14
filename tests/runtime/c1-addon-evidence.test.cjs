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
        log.push('VPK_SOURCE file=materials/'+name+'.vtf winner="D:/cycle-source/'+path+'"',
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

test('C1 cycle rejects missing transitions, stale sources and invalid captures', () => {
    const log = sample();
    for (const [from,to] of [
        ['Map: c1m1_hotel',''], ['CYCLE_END_RETURN','CYCLE_END_REVERSE'],
        ['CYCLE_COMPLETE',''], ['addons/workshop/123.vpk','addons/manual.vpk'],
        ['winner="D:/cycle-source/addons/manual.vpk"','winner="D:/cycle-source/addons/workshop/123.vpk"'],
        ['setpos 2300','setpos 2100'], ['cycle_DISABLE.jpg','other.jpg']
    ]) {
        assert(log.includes(from),from);
        assert.throws(()=>verifyCycle(log.replace(from,to)),from);
    }
});
