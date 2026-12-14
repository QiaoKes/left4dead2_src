'use strict';

// Supply mounted VPKs in observed order. This deliberately does not infer
// session priorities, loose files or BSP overrides from an addon list.
const { indexVpk } = require('./vpk-index.cjs');
const { createHash } = require('node:crypto');
const assert = require('node:assert/strict');

function modelHeader(name, data) {
    // Disk offsets from studio.h and optimize.h, independent of host pointer size.
    const [magic, version, size, checksum] = name.endsWith('.mdl') ? ['IDST', 49, 80, 8] :
        name.endsWith('.vvd') ? ['IDSV', 4, 64, 8] : [null, 7, 36, 16];
    if (data.length < size || (magic && data.toString('latin1', 0, 4) !== magic)) return { status: 'invalid_header' };
    const actual = data.readUInt32LE(magic ? 4 : 0);
    if (actual !== version) return { status: 'unsupported_version', version: actual };
    return { status: 'ok', checksum: data.readUInt32LE(checksum) };
}

function inspect(resource, archives) {
    const key = resource.toLowerCase().replaceAll('\\', '/');
    assert(archives.length && !key.includes(':') && key.split('/').every(p => p && p !== '.' && p !== '..'),
        'Expected a relative resource name followed by VPKs in highest priority first order');
    const model = key.endsWith('.mdl');
    const names = model ? [key, key.slice(0, -4) + '.vvd', key.slice(0, -4) + '.dx90.vtx'] : [key];
    const rows = names.map(name => ({ name, candidates: [] }));
    const issues = [];
    for (const archive of archives) {
        const index = new Map();
        try {
            indexVpk(archive, new Set(names), index);
        } catch (error) {
            issues.push({ archive, reason: error.message });
            // Partial input means a lower-priority candidate cannot be declared the winner.
            for (const row of rows) if (!row.candidates.length) row.uncertain = true;
            continue;
        }
        for (const row of rows) {
            const entry = index.get(row.name);
            if (!entry) continue;
            const { source, crc, data } = entry;
            const sha256 = createHash('sha256').update(data).digest('hex');
            const candidate = { archive, source, crc, bytes: data.length, sha256 };
            if (model) candidate.header = modelHeader(row.name, data);
            if (row.candidates.length) candidate.sameAsFirst = row.candidates[0].sha256 === sha256;
            row.candidates.push(candidate);
        }
    }
    for (const row of rows) {
        row.status = row.uncertain ? 'unknown' : row.candidates.length ? 'found' : 'absent_in_supplied_vpks';
        if (row.status === 'found') row.winner = row.candidates[0].archive;
    }
    const report = { rows, issues };
    if (model) {
        const headers = rows.map(row => row.status === 'found' && row.candidates[0].header);
        report.modelChecksums = headers.some(h => !h || h.status !== 'ok') ? 'unknown' :
            headers.every(h => h.checksum === headers[0].checksum) ? 'match' : 'mismatch';
    }
    return report;
}

if (require.main === module) {
    const [, , resource, ...archives] = process.argv;
    if (!resource || !archives.length) throw Error('Usage: node scripts/inspect-vpk.cjs <resource> <highest.vpk> [lower.vpk ...]');
    const result = inspect(resource, archives);
    console.log(JSON.stringify(result, null, 2));
    if (result.issues.length || result.rows.some(row => !row.winner) ||
        (result.modelChecksums && result.modelChecksums !== 'match')) process.exitCode = 1;
}
module.exports = { inspect };
