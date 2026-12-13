'use strict';

// The four slabs of this particular texture meet at its exact midlines.
// Each generated file corresponds to the stock crop with the same index.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const { execFileSync } = require('node:child_process');
const { describePng } = require('./ai-floor-export.cjs');
const { stockFloor } = require('./ai-floor-source.cjs');
const root = path.resolve(__dirname, '../build/perf/ai-floor-source');
const [action, name] = process.argv.slice(2);
assert(['split', 'join'].includes(action) && /^[a-z0-9][a-z0-9_-]{0,63}$/i.test(name || ''),
    'Usage: node scripts/ai-floor-slabs.cjs <split|join> <run-name>');
const dir = path.join(root, name);
const source = JSON.parse(fs.readFileSync(path.join(root, 'source.json')));
assert.deepEqual(source.dependencies, stockFloor().dependencies, 'Stock source changed');
const input = path.join(root, 'stock.png');
assert.equal(describePng(fs.readFileSync(input), 512).sha256, source.image.sha256);
const ids = [0, 1, 2, 3];
const png = (args, output) => execFileSync('ffmpeg',
    ['-v', 'error', '-nostdin', '-n', ...args, '-frames:v', '1', output], { windowsHide: true });
const info = file => {
    const { width, height, sha256 } = describePng(fs.readFileSync(file), 1);
    return { file: path.basename(file), width, height, sha256 };
};
if (action === 'split') {
    fs.mkdirSync(dir);
    for (const i of ids) {
        png(['-i', input, '-vf', 'crop=256:256:' + (i % 2 * 256) + ':' + (i >> 1) * 256],
            path.join(dir, 'slab-' + i + '.png'));
    }
} else {
    assert(!fs.lstatSync(dir).isSymbolicLink());
    const files = ids.map(i => path.join(dir, 'gen-' + i + '.png'));
    const parts = ids.map(i => ({ crop: info(path.join(dir, 'slab-' + i + '.png')), model: info(files[i]) }));
    assert(parts.every(p => p.model.width === parts[0].model.width && p.crop.width === 256), 'Unexpected slab size');
    const output = path.join(dir, 'slabs.png');
    png([...files.flatMap(f => ['-i', f]), '-filter_complex', '[0][1]hstack[a];[2][3]hstack[b];[a][b]vstack'], output);
    const result = info(output);
    assert.equal(result.width, parts[0].model.width * 2);
    fs.writeFileSync(path.join(dir, 'slabs.json'), JSON.stringify({ original: source.image, parts, result }, null, 2) + '\n', { flag: 'wx' });
}
console.log(dir);
