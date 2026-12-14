'use strict';
const { test } = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const { parseAddonList, audit } = require('../../scripts/audit-addon-state.cjs');

test('addon list parser preserves order and disabled entries', () => {
  const list = parseAddonList('"AddonList" { "workshop\\123.vpk" "1" "manual.vpk" "0" }');
  assert.deepEqual(list, [{ name: 'workshop/123.vpk', enabled: true }, { name: 'manual.vpk', enabled: false }]);
});

test('addon list parser accepts UTF-16LE KeyValues', () => {
  const value = Buffer.concat([Buffer.from([0xff, 0xfe]), Buffer.from('AddonList { "a.vpk" 1 }', 'utf16le')]);
  assert.deepEqual(parseAddonList(value), [{ name: 'a.vpk', enabled: true }]);
});

test('addon list parser rejects directives, traversal and partial entries', () => {
  for (const value of ['#include "x"\nAddonList {}', 'AddonList { ../x.vpk 1 }', 'AddonList { x.vpk }', 'OtherList {}'])
    assert.throws(() => parseAddonList(value));
});

test('offline audit detects missing enabled packages and keeps disabled packages valid', () => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'l4d2-addon-'));
  fs.mkdirSync(path.join(root, 'addons', 'workshop'), { recursive: true });
  fs.writeFileSync(path.join(root, 'addons', 'workshop', '123.vpk'), 'fixture');
  fs.writeFileSync(path.join(root, 'addonlist.txt'), 'AddonList { "workshop/123.vpk" 1 "manual.vpk" 0 }');
  const report = audit(root);
  assert.equal(report.pass, true);
  assert.deepEqual(report.missingEnabled, []);
  assert.equal(report.entries[1].enabled, false);
});

test('audit reports source mutation against a baseline', () => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'l4d2-addon-'));
  fs.mkdirSync(path.join(root, 'addons'), { recursive: true });
  fs.writeFileSync(path.join(root, 'addons', 'a.vpk'), 'before');
  fs.writeFileSync(path.join(root, 'addonlist.txt'), 'AddonList { "a.vpk" 1 }');
  const first = audit(root);
  fs.writeFileSync(path.join(root, 'addons', 'a.vpk'), 'after');
  const second = audit(root, path.join(root, 'addonlist.txt'), Object.fromEntries(first.files.map(x => [x.name, { bytes: x.bytes, sha256: x.sha256 }])));
  assert.equal(second.pass, false);
  assert.deepEqual(second.sourceMutation, ['a.vpk']);
});

test('audit rejects a missing addon list instead of treating it as an empty valid state', () => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'l4d2-addon-'));
  fs.mkdirSync(path.join(root, 'addons'), { recursive: true });
  const report = audit(root);
  assert.equal(report.listPresent, false);
  assert.equal(report.pass, false);
});

test('audit accepts the wrapped report shape as a baseline source', () => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'l4d2-addon-'));
  fs.mkdirSync(path.join(root, 'addons'), { recursive: true });
  fs.writeFileSync(path.join(root, 'addons', 'a.vpk'), 'same');
  fs.writeFileSync(path.join(root, 'addonlist.txt'), 'AddonList { "a.vpk" 1 }');
  const first = audit(root);
  const wrapped = { report: first };
  const baseline = wrapped.report.files.reduce((o, x) => (o[x.name] = { bytes: x.bytes, sha256: x.sha256 }, o), {});
  const second = audit(root, path.join(root, 'addonlist.txt'), baseline);
  assert.equal(second.unchangedFromBaseline, true);
  assert.equal(second.pass, true);
});

test('offline lifecycle keeps order through enable, update, disable, remove and restore', () => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'l4d2-addon-'));
  fs.mkdirSync(path.join(root, 'addons'), { recursive: true });
  const list = path.join(root, 'addonlist.txt');
  const states = [
    ['enable', 'AddonList { "a.vpk" 1 }', true],
    ['update', 'AddonList { "a.vpk" 1 }', true],
    ['disable', 'AddonList { "a.vpk" 0 }', true],
    ['remove', 'AddonList {}', true],
    ['restore', 'AddonList { "a.vpk" 1 }', true]
  ];
  for (const [name, text] of states) {
    fs.writeFileSync(list, text);
    if (name === 'enable') fs.writeFileSync(path.join(root, 'addons/a.vpk'), 'v1');
    if (name === 'remove') fs.rmSync(path.join(root, 'addons/a.vpk'), { force: true });
    if (name === 'restore') fs.writeFileSync(path.join(root, 'addons/a.vpk'), 'v1');
    const report = audit(root);
    assert.equal(report.pass, true);
    assert.equal(report.entries[0]?.name, name === 'remove' ? undefined : 'a.vpk');
  }
});

test('audit rejects malformed baseline entries', () => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'l4d2-addon-'));
  fs.mkdirSync(path.join(root, 'addons'), { recursive: true });
  fs.writeFileSync(path.join(root, 'addonlist.txt'), 'AddonList {}');
  assert.throws(() => audit(root, path.join(root, 'addonlist.txt'), { bad: { bytes: 1 } }));
});
