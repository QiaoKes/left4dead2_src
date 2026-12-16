"""Cross-check MaterialExec diagnostics without a mounted installation."""
import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'scripts'))
import material_review as review


class MaterialReviewTests(unittest.TestCase):
    def setUp(self):
        self.wall = dict(shader='vertexlitgeneric', params={})
        self.inventory = dict(materials={'wall': self.wall}, maps={}, models={},
                              inputs={'update/materials/wall.vmt': 'hash'})
        self.issues = {'wall': dict(shader='vertexlitgeneric', rejected=True)}
        self.vcs = {'p': {'aliases': {'10': 20}, 'groups': {'20': [0]}}}
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.trace = Path(temp.name) / 'trace.jsonl'
        self.draw = dict(api='dx9', version=1, draw=1, frame=2, material='Materials/Wall.VMT',
                         vs=['v', 1, -1], ps=['p', 10, 0])
        self.table = Path(temp.name) / 'table.h'
        self.table.write_text('{false, "p", 20, 0, {sm5_aa, sizeof(sm5_aa), false}},\n', 'ascii')

    def report(self):
        self.trace.write_text(json.dumps(self.draw) + '\n', 'utf8')
        return review.review(self.inventory, {'source_issues': self.issues}, self.vcs,
                             self.table, [self.trace])

    def test_model_search_order_and_vmt_users(self):
        self.inventory['materials']['first/wall'] = self.wall
        self.inventory['materials']['patch'] = dict(self.wall, includes=['wall'])
        self.inventory['models'] = {
            'a': dict(paths=['first', ''], textures=['wall']),
            'b': dict(paths=[''], textures=['wall'])}
        row = self.report()['source_issues']['wall']
        self.assertEqual(row['models'], ['b'])
        self.assertEqual(row['vmt_users'], ['patch'])
        self.assertEqual(row['source'], 'update/materials/wall.vmt')
        self.assertTrue(row['rejected'])

    def test_override_suppresses_global_reference_and_draw_attribution(self):
        self.inventory['maps']['maps/x.bsp'] = dict(overrides={'wall': self.wall},
                                                     materials=['wall'], local_models={})
        self.issues['maps/x.bsp:wall'] = self.issues['wall']
        report = self.report()
        self.assertEqual(report['summary']['ambiguous_scope'], 1)
        self.assertFalse(report['source_issues']['wall']['referenced_by'])
        self.assertEqual(report['source_issues']['maps/x.bsp:wall']['referenced_by'], ['maps/x.bsp'])

    def test_alias_target_alone_cannot_service_the_original_draw_key(self):
        report = self.report()
        self.assertEqual(report['summary']['dx9_missing'], 1)
        row = report['source_issues']['wall']['draws'][0]
        self.assertEqual(row['vs']['key'], ('v', 1, 0))
        self.assertEqual(row['ps']['alias'], 20)
        self.assertIsNone(row['ps']['symbol'])
        self.table.write_text(self.table.read_text('ascii') +
                              '{false, "p", 10, 0, {sm5_aa, sizeof(sm5_aa), false}},\n', 'ascii')
        report = self.report()
        self.assertEqual(report['summary']['dx9_missing'], 0)
        self.assertTrue(report['source_issues']['wall']['draws'][0]['ps']['same_symbol'])

    def test_unverified_dynamic_index_and_dx11_do_not_prove_a_dx9_gap(self):
        self.draw['ps'][2] = 1
        self.assertEqual(self.report()['summary']['dx9_missing'], 0)
        self.draw['api'] = 'dx11'
        self.draw['ps'][2] = 0
        self.assertEqual(self.report()['summary']['dx9_missing'], 0)

    def test_unexpected_capture_version_is_rejected(self):
        self.draw['version'] = 2
        with self.assertRaisesRegex(ValueError, 'unsupported trace'):
            self.report()


if __name__ == '__main__':
    unittest.main()
