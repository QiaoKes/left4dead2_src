"""Synthetic inventories for full retail VCS audits."""
from contextlib import redirect_stdout
import io
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'scripts'))
import shader_vcs_coverage as coverage


def alias_vcs():
    # Static IDs 0 and 1 share a single dynamic ID 0. Static ID 2 is absent.
    data = struct.pack('<III4sI', 0x8000000c, 0, 4, b'test', 0xffffffff)
    return (struct.pack('<7I', 6, 3, 1, 0, 0, 2, 0) +
            struct.pack('<7I', 0, 56, 0xffffffff, 56 + len(data), 1, 1, 0) + data)


class Coverage(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.table = self.root/'table.h'
        self.out = self.root/'result.json'
        (self.root/'fxc').mkdir()
        (self.root/'fxc/demo_ps30.vcs').write_bytes(alias_vcs())
        self.inc = self.root/'demo_ps30.inc'
        self.inc.write_text('{"MODE", 0, 2} return (1 * m_nMODE) + 0; return 0;')

    def run_audit(self, *ids, stage='false', expected=1):
        entries = ''.join('    {' + stage + ', "demo_ps30", ' + str(i) +
                          ', 0, {sm5_a, sizeof(sm5_a), false}},\n' for i in ids)
        self.table.write_text('static const Variant kVariants[] = {\n' + entries + '};\n')
        with redirect_stdout(io.StringIO()):
            code = coverage.main(['--vcs', str(self.root), '--includes', str(self.root),
                                  '--table', str(self.table), '--out', str(self.out), '--strict'])
        self.assertEqual(code, expected)
        return json.loads(self.out.read_text())

    def test_aliases_count_but_unused_space_does_not(self):
        result = self.run_audit(0, 1, expected=0)
        self.assertEqual(result['summary']['valid'], 2)
        result = self.run_audit(0, 2)
        self.assertEqual(result['summary']['missing'], 1)
        self.assertEqual(result['programs']['fxc/demo_ps30.vcs']['not_in_vcs'], [[2, 0]])

    def test_inc_mismatch_does_not_shrink_valid_set(self):
        self.inc.write_text('return 0; return 0;')
        result = self.run_audit(0, 1)
        self.assertEqual(result['summary']['covered'], 2)
        self.assertEqual(result['summary']['matched_layout_covered'], 0)

    def test_wrong_stage_and_truncated_file_fail_closed(self):
        (self.root/'broken.vcs').write_bytes(b'bad')
        result = self.run_audit(0, 1, stage='true')
        self.assertEqual(result['summary']['unreadable'], 1)
        self.assertEqual(result['summary']['generated_only_programs'], 1)
        self.assertEqual(result['summary']['covered'], 0)

    def test_legacy_dictionary_with_skipped_entry(self):
        (self.root/'vsh').mkdir()
        payload = struct.pack('<7I4i', 4, 2, 2, 0, 0, 0, 0, -1, 0, 44, 4) + b'test'
        (self.root/'vsh/legacy.vcs').write_bytes(payload)
        result = self.run_audit(0, 1)
        self.assertEqual(result['missing_programs'], ['vsh/legacy.vcs'])
        self.assertEqual(result['summary']['valid'], 3)
        self.assertEqual(result['summary']['missing'], 1)

    def test_duplicate_key_rejected(self):
        with self.assertRaisesRegex(ValueError, 'duplicate'):
            self.run_audit(0, 0)


if __name__ == '__main__':
    unittest.main()
