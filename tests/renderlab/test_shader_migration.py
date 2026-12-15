"""Offline regression tests for the PC shader toolchain."""
import itertools
from pathlib import Path
import struct
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'scripts'))
import shader_audit as audit
import shader_infected as infected
import shader_migrate as migrate
import shader_vcs as vcs


class ComboTests(unittest.TestCase):
    def test_original_offsets(self):
        dims = audit.dimensions(audit.STD/'fxctmp9/lightmappedgeneric_ps20b.inc')
        values = audit.decode(dims, 9437952, 2)
        self.assertEqual({k: v for k, v in values.items() if v},
                         {'DETAIL_BLEND_MODE': 12, 'BASEALPHAENVMAPMASK': 1, 'FASTPATH': 1})
        with self.assertRaises(ValueError):
            audit.decode(dims, 9437953, 2)
        with self.assertRaises(ValueError):
            audit.decode(dims, 0, 8)

    def test_explain_keeps_failure_location_and_zero_values(self):
        program = 'lightmappedgeneric_ps20b'
        dims = audit.dimensions(audit.STD/'fxctmp9'/f'{program}.inc')
        sample = dict(log='console.log', line=55)
        key = program, 81798368, 3
        item = audit.explain({program: dict(dimensions=dims)}, key, sample)
        self.assertEqual(item['first'], sample)
        self.assertEqual(item['parameters']['DETAIL_BLEND_MODE'], 0)
        self.assertEqual(item['parameters']['NORMALMAPALPHAENVMAPMASK'], 1)
        self.assertIn('unresolved', audit.explain({}, key, sample))

    def test_count_and_skip(self):
        dims = {'FOG': {'maximum': 1}, 'LIGHT': {'maximum': 2}, 'COLOR': {'maximum': 1}}
        rules = [audit.parse_skip(text, dims) for text in (
            'defined $FOG && !$FOG && ($LIGHT > 0)', 'defined($ABSENT) && $ABSENT',
            '$LIGHT == 2 && $COLOR != 0')]
        expected = sum(not ((not f and n > 0) or (n == 2 and c))
                       for f, n, c in itertools.product(range(2), range(3), range(2)))
        self.assertEqual(audit.count_allowed(dims, rules), expected)
        with self.assertRaises(ValueError):
            audit.count_allowed(dims, [audit.parse_skip('$ABSENT', dims)])
        with self.assertRaises(ValueError):
            audit.parse_skip('call($FOG)', dims)

    def test_headers_and_profile_filtering(self):
        deps, skips, problems = audit.inputs(audit.source_map()['flashlight_ps30'], 'ps30')
        self.assertIn('common_ps_fxc.h', deps)
        self.assertFalse(problems)
        self.assertFalse(any('[ps20]' in rule for rule in skips))
        self.assertTrue(any('DETAIL_BLEND_MODE == 6' in rule for rule in skips))

    def test_vcs_static_offsets_alias_and_stride(self):
        # One static key, two dynamic IDs, one duplicate group.
        raw = struct.pack('<6I', 0, 4, 0x1111, 1, 4, 0x2222)
        block = struct.pack('<I', 0x80000000 | len(raw)) + raw + struct.pack('<I', 0xffffffff)
        head = struct.pack('<7I', 6, 4, 2, 0, 0, 2, 0)
        index = struct.pack('<7I', 0, 56, 0xffffffff, 56+len(block), 1, 1, 0)
        dims = {'A': dict(maximum=1, kind='static'), 'B': dict(maximum=1, kind='dynamic')}
        records = {}
        groups, aliases, info = vcs.decode_vcs(head + index + block, dims, records)
        self.assertEqual(records, {0: {0: struct.pack('<I', 0x1111), 1: struct.pack('<I', 0x2222)}})
        self.assertEqual(groups, {0: [0, 1]})
        self.assertEqual(aliases, {2: 0})
        self.assertTrue(info['same_layout_size'])
        with self.assertRaises(ValueError):
            vcs.decode_vcs(head + index + block[:-1], dims)
        with self.assertRaises(ValueError):
            vcs.decode_vcs(head + index + block, {'A': dims['A']})
        with self.assertRaises(ValueError):
            vcs.dynamic_ids(block, 1)
        with self.assertRaises(ValueError):
            vcs.unpack(1, b'LZMA' + bytes(4))


class InfectedTests(unittest.TestCase):
    def test_dx9_binding_and_instruction_comparison(self):
        version = 0xffff0300
        header = struct.pack('<7I', 28, 0, version, 1, 28, 0, 0)
        entry = struct.pack('<I4HII', 48, 3, 5, 1, 0, 0, 0)
        ctab = b'CTAB'+header+entry+b'LUT\0'
        prefix = struct.pack('<II', version, (len(ctab)//4 << 16) | 0xfffe)
        body = struct.pack('<4I', 0x0200001f, 0x90000000, 0xa00f0805, 0xffff)
        data = prefix+ctab+body
        result = infected.signature(data, version)
        self.assertEqual(result['bindings'], {'LUT': [3, 5, 1]})
        renamed = infected.signature(data.replace(b'LUT', b'TEX'), version)
        self.assertNotEqual(result['bindings'], renamed['bindings'])
        self.assertEqual(result['instructions'], renamed['instructions'])
        changed = infected.signature(data[:-8]+struct.pack('<II', 0xa00f0806, 0xffff), version)
        self.assertNotEqual(result['declarations'], changed['declarations'])
        self.assertNotEqual(result['instructions'], changed['instructions'])
        for invalid in (data[:-4], data[:-1], data[:16], data+bytes(4), data.replace(b'LUT\0', b'LONG')):
            with self.assertRaises(ValueError):
                infected.signature(invalid, version)

    def test_retail_high_offset_is_not_a_frozen_macro(self):
        for profile, offset in [('ps20', 320), ('ps20b', 3840), ('ps30', 7680), ('vs30', 32)]:
            dims = audit.dimensions(audit.STD/'fxctmp9'/f'infected_{profile}.inc')
            with self.assertRaises(ValueError):
                audit.decode(dims, offset, 0)
        dims = audit.dimensions(audit.STD/'fxctmp9/infected_ps30.inc')
        self.assertEqual({k: v for k, v in audit.decode(dims, 2940, 2).items() if v},
                         dict(EYEGLOW=1, BURNDETAILTEXTURE=1, DETAILTEXTURE=1, NUM_LIGHTS=2))


class TranslationTests(unittest.TestCase):
    def test_stage_specific_position_and_color(self):
        source = audit.source_map()['rendertargetblit_vs20'].read_text('latin1')
        code, _ = migrate.translate(source, True, {})
        self.assertRegex(code, r'vPos\s*:\s*POSITION;')
        self.assertRegex(code, r'projPos\s*:\s*SV_Position;')
        self.assertIn('SetPosition(raster, result.projPos', code)
        source = audit.source_map()['unlitgeneric_ps20b'].read_text('latin1')
        code, slots = migrate.translate(source, False, {})
        self.assertEqual(slots['samplers'], {0: 'TextureSampler'})
        self.assertIn('tex_TextureSampler.Sample(samp_TextureSampler,', code)
        self.assertIn('SV_Target0', code)
        self.assertIn('TestAlpha(result.a)', code)
        self.assertNotIn('FinalOutput( result,', code)

    def test_unhandled_paths_fail_closed(self):
        for code in ['#include "unknown.h"', 'float4 main():COLOR { return FinalOutput(0,1,2,3); }',
                     'sampler2D tex : register(s1); float4 main():COLOR {return texCUBE(tex,0);}']:
            with self.subTest(code=code), self.assertRaises(ValueError):
                migrate.translate(code, False, {})


if __name__ == '__main__':
    unittest.main()
