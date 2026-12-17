"""Offline Infected alias checks use synthetic byte strings only."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'scripts'))
from shader_model_catalog import infected_variants


class InfectedCatalog(unittest.TestCase):
    def test_only_identical_bytecode_can_reuse_an_anchor(self):
        dims = {'EYEGLOW': dict(weight=1920, maximum=1)}
        codes = {0: {0: b'base'}, 1920: {0: b'eye'}, 30720: {0: b'eye'}, 61440: {0: b'different'}}
        rows = list(infected_variants('ps30', dims, codes, {32640: 0}, codes, ['EYEGLOW']))
        self.assertEqual(rows, [(0, 0, (0, 0, 0)), (1920, 0, (1, 0, 0)),
                                (30720, 0, (1, 0, 0)), (32640, 0, (0, 0, 0))])

    def test_new_modes_do_not_override_lower_keys(self):
        codes = {0: {0: b'base'}, 7680: {0: b'fog', 1: b'unverified'},
                 15360: {0: b'direct'}, 23040: {0: b'fog'}}
        rows = list(infected_variants('ps30', {}, codes, {}, codes, []))
        self.assertEqual(rows, [(0, 0, (0, 0)), (7680, 0, (0, 1)),
                                (15360, 0, (1, 0)), (23040, 0, (0, 1))])

    def test_fixed_function_fog_requires_proven_equality(self):
        codes = {0: {0: b'vertex'}, 192: {0: b'hardware', 1: b'vertex'}}
        rows = list(infected_variants('vs20', {}, codes, {}, codes, []))
        self.assertEqual(rows, [(0, 0, (0, 0)), (192, 1, (0, 0))])


if __name__ == '__main__':
    unittest.main()
