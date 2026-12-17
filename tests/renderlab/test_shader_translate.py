"""Offline translation must preserve every missing key, including VCS aliases."""
from hashlib import sha256
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'scripts'))
from shader_translate import extract, compile_batch


class Translation(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.folder = self.root/'test_ps30'
        self.code = struct.pack('<2I', 0xffff0300, 0xffff)
        payload = struct.pack('<3I', 0x80000010, 0, 8) + self.code + bytes.fromhex('ffffffff')
        self.data = (struct.pack('<7I', 6, 3, 1, 0, 0, 2, 0) +
                     struct.pack('<9I', 0, 64, 0xffffffff, 64 + len(payload), 2, 1, 0, 2, 0) + payload)

    def test_shared_aliases_preserved_once(self):
        report = extract(self.data, {(0, 0), (7, 0)}, 'ps', self.folder)
        self.assertEqual((report['missing'], report['shared'], report['new']), (2, 2, 0))
        digest = sha256(self.code).hexdigest()
        self.assertEqual(json.loads((self.folder/'keys.json').read_bytes()),
                         {digest: dict(shared=True, keys=[[1, 0], [2, 0]])})
        self.assertEqual((self.folder/(digest + '.bin')).read_bytes(), self.code)
        with self.assertRaises(FileExistsError):
            extract(self.data, set(), 'ps', self.folder)

    def test_incorrect_stage_rejected(self):
        with self.assertRaisesRegex(ValueError, 'stage'):
            extract(self.data, set(), 'vs', self.folder)

    @patch('shader_translate.subprocess.run')
    def test_partial_or_aborted_compilation(self, run):
        report = extract(self.data, set(), 'ps', self.folder)
        result = dict(summary=report, programs={self.folder.name: report}, skipped={})
        run.return_value.stdout = b'unsupported'
        run.return_value.returncode = 1
        self.assertTrue(compile_batch(self.root, result, Path(__file__), 1))
        summary = json.loads((self.root/'compile.json').read_bytes())['summary']
        self.assertEqual(summary, dict(compiled=0, candidate_keys=0, failed=1))
        run.return_value.returncode = 0
        with self.assertRaisesRegex(ValueError, 'aborted'):
            compile_batch(self.root, result, Path(__file__), 1)
