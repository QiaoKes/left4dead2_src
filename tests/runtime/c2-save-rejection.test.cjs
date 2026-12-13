'use strict';
const {test} = require('node:test');
const assert = require('node:assert/strict');
const {verify} = require('./c2-save-rejection.cjs');

const sample = `maxplayers set to 18
C1_AUDIT map=c1m1_hotel cheats=0 ever=0 lan=1 scripted=1 coop=1
Map: c1m1_hotel
C2_BEGIN
"maxplayers" is "18"
"mininum_maxplayers" is "18"
"absolute_maxplayers" is "18"
"default_maxplayers" is "18"
"sv_cheats" = "0"
Can't save multiplayer games.
Can't load in multiplayer games.
C2_END`;

test('accept only the native multiplayer rejection on a clean LAN server', () => {
  verify(sample);
  for (const field of ['cheats=0','ever=0','lan=1','coop=1','"sv_cheats" = "0"', 'C2_END']) {
    assert.throws(() => verify(sample.replace(field, 'missing')));
  }
  assert.throws(() => verify(sample + '\nC1_AUDIT cheat_activation'));
});

test('missing slots, inactive player, and missing save are distinct failures', () => {
  for (const [before, after] of [
    ['"mininum_maxplayers" is "18"', '"mininum_maxplayers" is "1"'],
    ["Can't save multiplayer games.", "Can't save if not active."],
    ["Can't load in multiplayer games.", "Can't load 'slot', file missing!"]
  ]) assert.throws(() => verify(sample.replace(before, after)));
});
