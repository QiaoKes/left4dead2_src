'use strict';

// Offline Workshop/mod audit. It never edits the source directory and does not
// claim that Steam synchronization or a game session succeeded.
const fs = require('node:fs');
const path = require('node:path');
const crypto = require('node:crypto');

function parseAddonList(text) {
  if (Buffer.isBuffer(text)) {
    if (text.length >= 2 && text[0] === 0xff && text[1] === 0xfe) text = text.toString('utf16le', 2);
    else text = text.toString('utf8');
  }
  if (typeof text !== 'string' || /#(?:include|base)\b/i.test(text))
    throw new Error('addonlist contains an unsupported directive');
  const body = text.replace(/\/\/[^\r\n]*/g, '');
  const match = /"?AddonList"?\s*\{([\s\S]*)\}/i.exec(body);
  if (!match || body.slice(match.index + match[0].length).trim())
    throw new Error('incomplete addonlist');
  const entries = [];
  const re = /"([^"\r\n]+)"|([^\s{}]+)/g;
  const tokens = [];
  let m;
  while ((m = re.exec(match[1]))) tokens.push(m[1] ?? m[2]);
  if (tokens.length % 2) throw new Error('addonlist has an incomplete entry');
  for (let i = 0; i < tokens.length; i += 2) {
    const name = tokens[i].replaceAll('\\', '/');
    if (!/^(?:workshop\/)?[^/\\]+\.vpk$/i.test(name) || name.includes('..'))
      throw new Error(`unsupported addon name: ${name}`);
    if (!/^[01]$/.test(tokens[i + 1])) throw new Error(`invalid state for ${name}`);
    entries.push({ name, enabled: tokens[i + 1] === '1' });
  }
  return entries;
}

function classifyVpk(file) {
  const categories = {}, names = [];
  try {
    const fd = fs.openSync(file, 'r');
    const header = Buffer.alloc(12); fs.readSync(fd, header, 0, 12, 0); fs.closeSync(fd);
    if (header.readUInt32LE(0) !== 0x55aa1234 || ![1, 2].includes(header.readUInt32LE(4))) return { status: 'invalid_header', categories, names };
    // The directory tree is intentionally inspected without loading payload chunks.
    const start = header.readUInt32LE(4) === 1 ? 12 : 28;
    const treeBytes = header.readUInt32LE(8);
    if (!treeBytes || treeBytes > 64 * 1024 * 1024 || start + treeBytes > fs.statSync(file).size) return { status: 'invalid_tree_size', categories, names };
    const tree = Buffer.alloc(treeBytes);
    const treeFd = fs.openSync(file, 'r'); fs.readSync(treeFd, tree, 0, tree.length, start); fs.closeSync(treeFd);
    let cursor = 0, count = 0;
    const token = () => { const end = tree.indexOf(0, cursor); if (end < cursor) throw new Error('unterminated'); const s = tree.toString('utf8', cursor, end).toLowerCase(); cursor = end + 1; return s; };
    for (let ext; (ext = token());) for (let dir; (dir = token());) for (let name; (name = token());) {
      const key = `${dir === ' ' ? '' : dir + '/'}${name}.${ext}`;
      const category = key.startsWith('materials/') ? 'materials' : key.startsWith('models/') ? 'models' : key.startsWith('scripts/') ? 'scripts' : key.startsWith('sound/') ? 'sound' : key.startsWith('particles/') ? 'particles' : key.startsWith('maps/') ? 'maps' : key.startsWith('cfg/') ? 'cfg' : 'other';
      categories[category] = (categories[category] || 0) + 1; names.push(key); count++;
      cursor += 18 + tree.readUInt16LE(cursor + 4);
    }
    if (cursor !== tree.length) throw new Error('invalid tree');
    return { status: 'ok', entries: count, categories, names };
  } catch (error) { return { status: 'invalid_tree', categories, names, reason: error.message }; }
}

function hashFile(file) {
  const hash = crypto.createHash('sha256');
  const fd = fs.openSync(file, 'r');
  const buffer = Buffer.allocUnsafe(1024 * 1024);
  try {
    let count;
    do {
      count = fs.readSync(fd, buffer, 0, buffer.length, null);
      if (count) hash.update(buffer.subarray(0, count));
    } while (count);
  } finally { fs.closeSync(fd); }
  return hash.digest('hex');
}

function inventory(addonsRoot) {
  const result = [];
  if (!fs.existsSync(addonsRoot)) return result;
  for (const entry of fs.readdirSync(addonsRoot, { withFileTypes: true })) {
    const full = path.join(addonsRoot, entry.name);
    if (entry.isDirectory()) {
      for (const child of inventory(full)) result.push({ ...child, name: `${entry.name}/${child.name}` });
    } else if (/\.vpk$/i.test(entry.name)) {
      const stat = fs.statSync(full);
      result.push({ name: entry.name, path: full, bytes: stat.size, sha256: hashFile(full) });
    }
  }
  return result.sort((a, b) => a.name.localeCompare(b.name));
}

function audit(root, listFile = path.join(root, 'addonlist.txt'), before = undefined) {
  if (before && (!Array.isArray(before) && typeof before !== 'object')) throw new Error('invalid baseline shape');
  if (before && !Array.isArray(before) && Object.values(before).some(x => !x || !Number.isSafeInteger(x.bytes) || x.bytes < 0 || !/^[a-f0-9]{64}$/i.test(x.sha256))) throw new Error('invalid baseline shape');
  const addons = path.join(root, 'addons');
  const listPresent = fs.existsSync(listFile);
  const listText = listPresent ? fs.readFileSync(listFile) : 'AddonList {}';
  const entries = parseAddonList(listText);
  const files = inventory(addons).map(file => ({ ...file, directory: classifyVpk(file.path) }));
  const byName = new Map(files.map(x => [x.name.toLowerCase(), x]));
  const missing = entries.filter(x => x.enabled && !byName.has(x.name.toLowerCase())).map(x => x.name);
  const duplicateNames = files.map(x => x.name.toLowerCase()).filter((x, i, a) => a.indexOf(x) !== i);
  const current = Object.fromEntries(files.map(x => [x.name, { bytes: x.bytes, sha256: x.sha256 }]));
  const changed = [];
  if (before) {
    const keys = new Set([...Object.keys(before), ...Object.keys(current)]);
    for (const key of keys) {
      if (JSON.stringify(before[key]) !== JSON.stringify(current[key])) changed.push(key);
    }
  }
  const sameContent = Object.values(files.reduce((out, file) => { (out[file.sha256] ||= []).push(file.name); return out; }, {})).filter(group => group.length > 1);
  const owners = {};
  for (const file of files) for (const resource of file.directory.names ?? []) (owners[resource] ||= []).push(file.name);
  const conflicts = Object.entries(owners).filter(([, group]) => new Set(group).size > 1).map(([resource, group]) => ({ resource, packages: [...new Set(group)] }));
  return {
    schema: 1,
    root: path.resolve(root),
    listFile: path.resolve(listFile),
    listPresent,
    entries,
    files,
    missingEnabled: missing,
    duplicateNames: [...new Set(duplicateNames)],
    sameSha256Packages: sameContent,
    sameNameConflicts: conflicts,
    unchangedFromBaseline: before ? changed.length === 0 : null,
    changedFromBaseline: changed,
    sourceMutation: changed.filter(name => name.toLowerCase().endsWith('.vpk')),
    pass: listPresent && missing.length === 0 && duplicateNames.length === 0 && (!before || changed.length === 0)
  };
}

function main(argv) {
  const args = Object.fromEntries(argv.slice(2).reduce((out, value, i, a) => {
    if (value.startsWith('--')) out.push([value.slice(2), a[i + 1] && !a[i + 1].startsWith('--') ? a[i + 1] : true]);
    return out;
  }, []));
  if (!args.root) throw new Error('usage: audit-addon-state.cjs --root <left4dead2> [--list file] [--before json] [--out json]');
  const baseline = args.before ? JSON.parse(fs.readFileSync(args.before, 'utf8')) : undefined;
  const baselineFiles = baseline?.files ?? baseline?.report?.files;
  if (args.before && (!Array.isArray(baselineFiles) || baselineFiles.some(x => !x || typeof x.name !== 'string' || !Number.isSafeInteger(x.bytes) || x.bytes < 0 || !/^[a-f0-9]{64}$/i.test(x.sha256)) || new Set((baselineFiles || []).map(x => x.name.toLowerCase())).size !== (baselineFiles || []).length)) throw new Error('invalid baseline shape');
  const before = baselineFiles?.reduce((o, x) => (o[x.name] = { bytes: x.bytes, sha256: x.sha256 }, o), {});
  const report = audit(args.root, args.list, before);
  if (args.out) fs.writeFileSync(args.out, JSON.stringify(report, null, 2) + '\n');
  console.log(JSON.stringify(report, null, 2));
  if (!report.pass) process.exitCode = 2;
}

if (require.main === module) {
  try { main(process.argv); } catch (error) { console.error(`audit-addon-state: ${error.message}`); process.exitCode = 1; }
}
module.exports = { parseAddonList, inventory, audit };
