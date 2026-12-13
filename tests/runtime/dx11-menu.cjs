'use strict';
const assert = require('node:assert/strict');
const fs = require('node:fs');

function scenario(phase) {
  assert.ok(['edit', 'restart'].includes(phase));
  const startup = phase === 'edit' ? '211110' : '300110';
  const script = ['Test_Wait 6', 'Test_SendKey \\r', 'Test_Wait 3'];
  const events = [], shots = [];
  function click(action, event = 'action=' + action) {
    script.push('Test_DX11Menu ' + action, 'Test_Wait 1');
    events.push(event);
  }
  function shot(name) {
    script.push('jpeg SHOT_' + name + ' 100', 'Test_Wait 1');
    shots.push(name);
  }
  function state(bits, name) {
    click('State', 'state=' + bits + ' custom=' + Number(bits === '300110') +
      ' iblEnabled=' + bits[1] + ' ssrEnabled=' + bits[2]);
    shot(name);
  }
  click('Video', 'startup=' + startup);
  shot('video');
  click('ShowAdvanced');
  shot('advanced');
  click('ShowDX11');
  state(startup, 'opened');
  if (phase === 'edit') {
    click('Defaults');
    state('000000', 'defaults');
    click('Preset');
    state('111000', 'medium');
    click('Close');
    click('Closed', 'closed=1');
    click('ShowDX11');
    state('211110', 'reopened');
    click('Preset');
    state('311111', 'ultra');
    click('PBR');
    state('300110', 'custom');
    click('Save');
  } else {
    click('Close');
  }
  click('Closed', 'closed=1');
  shot('closed');
  script.push('echo DX11_END_' + phase, 'quit');
  return {script, events, shots};
}

function verify(phase, log, profile) {
  const events = Array.from(log.matchAll(/DX11_MENU ([^\r\n]+)/g), m => m[1].trim());
  assert.deepEqual(events, scenario(phase).events);
  assert.ok(log.includes('DX11_END_' + phase));
  assert.deepEqual(profile, Buffer.from('v1 300110\n'));
}

module.exports = { scenario, verify };
if (require.main === module) {
  const [, , phase, dir] = process.argv;
  if (!dir) console.log(JSON.stringify(scenario(phase)));
  else verify(phase, fs.readFileSync(dir + '/console.log', 'utf8'), fs.readFileSync(dir + '/profile.txt'));
}
