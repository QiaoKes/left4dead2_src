'use strict';
const {test} = require('node:test');
const assert = require('node:assert/strict');
const {scenario, verify} = require('./dx11-menu.cjs');
const profile = Buffer.from('v1 300110\n');
const log = phase => scenario(phase).events.map(e => 'DX11_MENU ' + e).join('\n') + '\nDX11_END_' + phase;

test('cancel reloads the original high preset, then save disables dependent controls', () => {
  const edit = scenario('edit');
  assert.deepEqual(edit.events.filter(e => e.startsWith('state=')), [
    'state=211110 custom=0 iblEnabled=1 ssrEnabled=1',
    'state=000000 custom=0 iblEnabled=0 ssrEnabled=0',
    'state=111000 custom=0 iblEnabled=1 ssrEnabled=1',
    'state=211110 custom=0 iblEnabled=1 ssrEnabled=1',
    'state=311111 custom=0 iblEnabled=1 ssrEnabled=1',
    'state=300110 custom=1 iblEnabled=0 ssrEnabled=0'
  ]);
  verify('edit', log('edit'), profile);
  verify('restart', log('restart'), profile);
  assert.equal(edit.shots.length, 9);
  assert.equal(scenario('restart').shots.length, 4);
});

test('reject missing, duplicated, failed, or reordered menu actions', () => {
  const original = log('edit');
  for (const value of ['', 'DX11_MENU action=Close\nDX11_MENU action=Close',
    'DX11_MENU error=unavailable action=Close', 'DX11_MENU action=Save']) {
    assert.throws(() => verify('edit', original.replace('DX11_MENU action=Close', value), profile));
  }
  assert.throws(() => verify('edit', original.replace('DX11_END_edit', ''), profile));
});

test('saved bytes, launcher and reopened form must agree after restart', () => {
  for (const value of ['v1 211110\n', 'v1 300110\r\n', 'v1 300110\nx']) {
    assert.throws(() => verify('restart', log('restart'), Buffer.from(value)));
  }
  for (const field of ['startup=300110', 'state=300110', 'custom=1', 'iblEnabled=0', 'ssrEnabled=0']) {
    assert.throws(() => verify('restart', log('restart').replace(field, 'missing'), profile));
  }
});
