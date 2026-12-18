const test = require('node:test');
const assert = require('node:assert/strict');
const { audit } = require('../../scripts/audit-mod-materials.cjs');
test('compare proxy errors by both material and proxy, ignoring duplicate warnings', () => {
    const line = 'Error: Material "models/A" : proxy "Tint" not found!\n';
    const result = audit(line + line, line.toLowerCase() + line.replace('Tint','Other'), '', __dirname);
    assert.deepEqual(result.shared, ['models/a | tint']);
    assert.deepEqual(result.clientOnly, ['models/a | other']);
    assert.deepEqual(result.stockOnly, []);
});
test('only count missing VTF paths once', () => {
    const line = 'RESOURCE_FAILURE file="materials/a.vtf" source="<missing>"\n';
    const result = audit('', line + line + line.replace('<missing>', 'addon'), '', __dirname);
    assert.equal(result.missing, 1);
    assert.deepEqual(result.candidates, []);
});
