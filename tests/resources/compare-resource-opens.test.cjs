'use strict';
const { test } = require('node:test');
const assert = require('node:assert/strict');
const { compare } = require('../../scripts/compare-resource-opens.cjs');

const header = 'thread\tresult\tpathID\trequest\tresolved\n';
const menu = 'Open( //GAME/resource/ui/mainmenu.res )';

test('compares physical opens independently from logical queries, stat and close', () => {
    const report = compare('---FS[a]:  open C:\\Game Root\\left4dead2_schinese\\resource\\x.res (0.230)\n' +
        '---FS:  stat maps/test.bsp (0.100)\n---FS:  close x.res abcd 1 (0.231)\n' + menu,
        '---FS:  open E:/left4dead2/resource/x.res (1.400)');
    assert.equal(report.observation, 'physical opens');
    assert.equal(report.rows.length, 1);
    assert.equal(report.categories.ui.shared, 1);
});

test('normalizes roots, aliases and packed names and preserves request counts', () => {
    const report = compare([menu, menu, 'Open( C:\\Game Root\\left4dead2\\maps\\hotel.bsp )',
        'Open( materials/x.vmt )', 'Open( media/logo.bik )', 'Open( sound/test.wav )',
        'Open( particles/dust.pcf )', 'Open( scripts/test.nut )', 'Open( models/props/chair.mdl )',
        'Open( console.log )'].join('\r\n'),
    '12:03:00: Open( D:/Game/update/pak01_dir.vpk/RESOURCE/UI/mainmenu.res )\nOpen( maps/hotel.bsp )\nOpen( resource/font.ttf )');
    assert.equal(report.comparable, true);
    for (const key of ['audio', 'particles', 'materials', 'models', 'maps', 'scripts', 'ui', 'video'])
        assert.equal(report.categories[key].x86, 1);
    assert.equal(report.categories.ui.shared, 1);
    assert.equal(report.categories.maps.shared, 1);
    assert.deepEqual(report.categories.ui.x64Only, ['resource/font.ttf']);
    assert.deepEqual(report.categories.video.x86Only, ['media/logo.bik']);
    assert.equal(report.rows.find(row => row.key === 'resource/ui/mainmenu.res').x86, 2);
    assert.equal(report.rows.length, 9);
    assert.equal(report.categories.video.x64Reads, null);
});

test('distinguishes worker reads and mixed results from all misses', () => {
    const report = compare(menu, 'Open( maps/intro.bsp )', header +
        'worker\topened\tGAME\tresource/ui/mainmenu.res\tC:/update/pak01_dir.vpk/resource/ui/mainmenu.res\n' +
        'main\tmiss\tMOD\tmaps/intro.bsp\t\n' +
        'main\topened\tGAME\tmaps/intro.bsp\tC:/Game/maps/intro.bsp\n' +
        'worker\tmiss\t\tsound/missing.wav\t\n# end\n');
    assert.equal(report.categories.ui.x64Reads.workerOnly, 1);
    assert.deepEqual(report.categories.maps.x64Reads.mixed, ['maps/intro.bsp']);
    assert.deepEqual(report.categories.audio.x64Reads.onlyMisses, ['sound/missing.wav']);
    assert.deepEqual(report.rows[1].reads.winners, ['C:/update/pak01_dir.vpk/resource/ui/mainmenu.res']);
    assert.deepEqual(report.rows[0].reads.pathIDs, ['GAME', 'MOD']);
});

test('suppresses difference claims if a side has no usable observations', () => {
    const report = compare('Open( console.log )', menu);
    assert.equal(report.comparable, false);
    assert.deepEqual(report.categories.ui.x64Only, []);
    assert.throws(() => compare(menu, menu, header + 'main\tmiss\t\tmedia/a.bik\t\n'), /Incomplete/);
    assert.throws(() => compare(menu, menu, header + 'bad\n# end\n'), /Malformed/);
});
