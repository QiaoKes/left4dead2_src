'use strict';
const {test} = require('node:test');
const assert = require('node:assert/strict');
const {scenario, verify} = require('./dx11-menu.cjs');
const profile = Buffer.from('v2 3001100\n');
const log = phase => scenario(phase).events.map(e => 'DX11_MENU ' + e).join('\n') + '\nDX11_END_' + phase;

test('cancel reloads the original high preset, then save disables dependent controls', () => {
  const edit = scenario('edit');
  assert.deepEqual(edit.events.filter(e => e.startsWith('state=')), [
    'state=2111101 custom=0 iblEnabled=1 ssrEnabled=1',
    'state=2111102 custom=1 iblEnabled=1 ssrEnabled=1',
    'state=0000000 custom=0 iblEnabled=0 ssrEnabled=0',
    'state=1110000 custom=0 iblEnabled=1 ssrEnabled=1',
    'state=2111101 custom=0 iblEnabled=1 ssrEnabled=1',
    'state=3111112 custom=0 iblEnabled=1 ssrEnabled=1',
    'state=3001102 custom=1 iblEnabled=0 ssrEnabled=0',
    'state=3001100 custom=1 iblEnabled=0 ssrEnabled=0'
  ]);
  verify('edit', log('edit'), profile);
  verify('restart', log('restart'), profile);
  assert.equal(edit.shots.length, 11);
  assert.equal(scenario('restart').shots.length, 4);
});

test('reject missing, duplicated, failed, or reordered menu actions', () => {
  const original = log('edit');
  for (const value of ['', 'DX11_MENU key=B\nDX11_MENU key=B',
    'DX11_MENU error=unavailable key=B', 'DX11_MENU action=Save']) {
    assert.throws(() => verify('edit', original.replace('DX11_MENU key=B', value), profile));
  }
  assert.throws(() => verify('edit', original.replace('DX11_END_edit', ''), profile));
});

test('saved bytes, launcher and reopened form must agree after restart', () => {
  for (const value of ['v1 211110\n', 'v2 3001100\r\n', 'v2 3001100\nx']) {
    assert.throws(() => verify('restart', log('restart'), Buffer.from(value)));
  }
  for (const field of ['startup=3001100', 'state=3001100', 'custom=1', 'iblEnabled=0', 'ssrEnabled=0']) {
    assert.throws(() => verify('restart', log('restart').replace(field, 'missing'), profile));
  }
});

test('focus follows active controls in both directions and controller save closes', () => {
  const edit = scenario('edit');
  assert.deepEqual(edit.events.filter(e => e.startsWith('focus=')).map(e => e.slice(6)), [
    'Preset', 'Preset', 'Preset', 'PBR', 'PBR', 'GTAO', 'SSGI', 'SMAA',
    'SSGI', 'GTAO', 'PBR', 'Preset', 'Save', 'SMAA', 'SMAA', 'Defaults', 'Cancel', 'Defaults', 'Save'
  ]);
  assert.deepEqual(edit.events.slice(-3), ['focus=Save', 'key=A', 'closed=1']);
  for (const [before, after] of [['focus=GTAO', 'focus=IBL'], ['focus=SMAA', 'focus=SSR'],
      ['focus=Save', 'error=focus'], ['key=Enter', 'key=A'], ['key=A', 'key=A\nDX11_MENU key=A']]) {
    assert.throws(() => verify('edit', log('edit').replace(before, after), profile));
  }
});
