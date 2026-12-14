'use strict';
const fs = require('node:fs');
const { crc32 } = require('node:zlib');
const assert = require('node:assert/strict');

function read(file, offset, length) {
    const fd = fs.openSync(file, 'r');
    try {
        assert(offset + length <= fs.fstatSync(fd).size, 'Truncated ' + file);
        const data = Buffer.alloc(length);
        assert.equal(fs.readSync(fd, data, 0, length, offset), length);
        return data;
    } finally { fs.closeSync(fd); }
}

function indexVpk(file, wanted, index) {
    const header = read(file, 0, 12);
    assert.equal(header.readUInt32LE(0), 0x55aa1234, file);
    const version = header.readUInt32LE(4);
    assert([1, 2].includes(version), file);
    const start = version === 1 ? 12 : 28;
    const tree = read(file, start, header.readUInt32LE(8));
    let cursor = 0;
    function token() {
        const end = tree.indexOf(0, cursor);
        assert(end >= cursor, 'Unterminated VPK name');
        const result = tree.toString('utf8', cursor, end).toLowerCase();
        cursor = end + 1;
        return result;
    }
    for (let ext; ext = token();) {
        for (let dir; dir = token();) {
            for (let name; name = token();) {
                const key = (dir === ' ' ? '' : dir + '/') + name + '.' + ext;
                const crc = tree.readUInt32LE(cursor);
                const preload = tree.readUInt16LE(cursor + 4);
                const part = tree.readUInt16LE(cursor + 6);
                const offset = tree.readUInt32LE(cursor + 8);
                const size = tree.readUInt32LE(cursor + 12);
                assert.equal(tree.readUInt16LE(cursor + 16), 0xffff);
                cursor += 18 + preload;
                assert(cursor <= tree.length);
                if (!wanted.has(key) || index.has(key)) continue;
                const prefix = tree.subarray(cursor - preload, cursor);
                const embedded = part === 0x7fff;
                const source = embedded ? file : file.replace(/_dir\.vpk$/i, '_' + String(part).padStart(3, '0') + '.vpk');
                assert(embedded || source !== file || !size, 'Missing split archive name');
                const data = size ? Buffer.concat([prefix, read(source, offset + (embedded ? start + tree.length : 0), size)]) : prefix;
                assert.equal(crc32(data), crc, key);
                index.set(key, { source, crc, data });
            }
        }
    }
    assert.equal(cursor, tree.length);
}

module.exports = { indexVpk };
