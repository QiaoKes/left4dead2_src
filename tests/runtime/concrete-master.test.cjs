'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const { inflateSync } = require('node:zlib');
const { createHash } = require('node:crypto');
const { makeMaster, png } = require('../../scripts/concrete-master.cjs');

test('fixed seed is repeatable and invalid tile sizes fail', () => {
    const bytes = makeMaster(256);
    assert.deepEqual(makeMaster(256), bytes);
    assert.notDeepEqual(makeMaster(256, 11), bytes);
    for (const n of [0, 255, 5000]) assert.throws(() => makeMaster(n));
});

test('preview decodes to the exact top-down RGB bytes', () => {
    const size = 128;
    const rgb = makeMaster(size);
    const preview = png(rgb, size);
    const start = preview.indexOf('IDAT');
    const data = inflateSync(preview.subarray(start + 4, start + 4 + preview.readUInt32BE(start - 4)));
    for (let y = 0; y < size; ++y) {
        const pos = y * (size * 3 + 1);
        assert.equal(data[pos], 0);
        assert.deepEqual(data.subarray(pos + 1, pos + 1 + size * 3), rgb.subarray(y * size * 3, (y + 1) * size * 3));
    }
});

test('4K courtyard tile has matching wrap and centre slab joints', () => {
    const n = 4096;
    const data = makeMaster();
    assert.equal(data.length, n * n * 3);
    assert.equal(createHash('sha256').update(data).digest('hex'),
        'c70c2e1552fe331dc7b728fc375b20c5f6ba97abe57870d2d411603cbc63af2a');
    for (const stride of [1, n]) {
        function seam(at) {
            let delta = 0, mean = 0;
            for (let i = 0; i < n; ++i) {
                const offset = i * (n / stride);
                const a = data[(offset + at * stride) * 3 + 1];
                const b = data[(offset + ((at + n - 1) % n) * stride) * 3 + 1];
                delta += Math.abs(a - b);
                mean += (a + b) / 2;
            }
            return { delta: delta / n, mean: mean / n };
        }
        const wrap = seam(0), middle = seam(n / 2);
        assert(Math.abs(wrap.delta - middle.delta) < 3);
        assert(Math.abs(wrap.mean - middle.mean) < 18);
        assert(Math.max(wrap.mean, middle.mean) + 30 < seam(n / 4).mean);
    }
});
