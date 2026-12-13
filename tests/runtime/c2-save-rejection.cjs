'use strict';
const assert = require('node:assert/strict');
const fs = require('node:fs');

function verify(log) {
  const lines = log.split(/\r?\n/).map(line => line.trim());
  assert.ok(!log.includes('C1_AUDIT cheat_activation'));
  assert.equal(lines.filter(line => line.startsWith('C1_AUDIT map=')).length, 1);
  const expected = [
    'maxplayers set to 18',
    'C1_AUDIT map=c1m1_hotel cheats=0 ever=0 lan=1 scripted=1 coop=1',
    'Map: c1m1_hotel',
    'C2_BEGIN',
    '"maxplayers" is "18"',
    '"mininum_maxplayers" is "18"',
    '"absolute_maxplayers" is "18"',
    '"default_maxplayers" is "18"',
    '"sv_cheats" = "0"',
    "Can't save multiplayer games.",
    "Can't load in multiplayer games.",
    'C2_END'
  ];
  let previous = -1;
  for (const marker of expected) {
    const index = lines.findIndex((line, i) => i > previous && line.startsWith(marker));
    assert.ok(index > previous, 'Missing or out of order: ' + marker);
    previous = index;
  }
}

module.exports = {verify};
if (require.main === module) verify(fs.readFileSync(process.argv[2], 'utf8'));
