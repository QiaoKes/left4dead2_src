"""Offline regression tests for the PC shader toolchain."""
import itertools
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'scripts'))
import shader_audit as audit
import shader_infected as infected
import shader_migrate as migrate
import shader_vcs as vcs


class ComboTests(unittest.TestCase):
    def test_missing_projection_checks_dynamic_id_on_aliased_vcs_block(self):
        program = 'phong_ps30'
        dims = audit.dimensions(audit.STD/'fxctmp9'/f'{program}.inc')
        keys = dict(aliases={24000: 23360}, groups={23360: [10]})
        with tempfile.TemporaryDirectory() as tmp:
            log = Path(tmp)/'console.log'
            log.write_text('DX11: failed boomer pass 0/1, VS phong_vs30[16,-1] PS phong_ps30[24000,10]\n')
            observed, missing, failed = audit.read_traces([log], {'phong_vs30': {(16, 0)}})
        key = program, 24000, 10
        self.assertEqual(set(missing), {key})
        self.assertEqual(observed, set(failed))
        self.assertEqual(len(observed), 2)
        item = audit.explain({program: dict(dimensions=dims)}, key, missing[key],
                             {key: audit.trace_evidence(keys, True, *key[1:])})
        self.assertEqual(item['vcs'], dict(canonical_static=23360, present=True, same_layout_size=True))
        self.assertEqual(item['parameters']['DETAIL_BLEND_MODE'], 2)
        self.assertEqual(item['parameters']['LIGHTWARPTEXTURE'], 1)
        self.assertFalse(audit.trace_evidence(keys, True, 24000, 0)['present'])
        self.assertFalse(audit.trace_evidence(keys, False, 24000, 10)['same_layout_size'])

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
    def test_registered_infected_keys_use_manifest_stage_and_indices(self):
        row = '{false, "infected_ps30", 2970, 5, {sm5_a0, sizeof(sm5_a0), false}},'
        ignored = row.replace('infected_ps30', 'infected_vs20').replace('false', 'true', 1)
        self.assertEqual(infected.registered_keys(ignored+'\n'+row),
                         {('infected_ps30', 2970, 5): 'sm5_a0'})
        for bad in (ignored, row+'\n'+row, row.replace('false', 'true', 1), row[:-2]):
            with self.assertRaises(ValueError):
                infected.registered_keys(bad)

    def test_eye_glow_input_only_discarded_by_literal_cmp(self):
        asm = """ps_3_0
        def c7, 0.5, 2, -1, -3
        dcl_texcoord5 v3.xyz
        mov r2.xyz, c7
        dp3 r3.z, v3, c22.w
        add r3.z, r3.z, r3.z
        cmp r3.z, r2.z, r3.z, c6.x"""
        old = asm.replace('dcl_texcoord5 v3', 'dcl t5').replace('v3', 't5')
        for profile in (asm, old):
            result = infected.eye_glow_selection(profile)
            self.assertEqual((result['literal'], result['selected']), ('c7.z', 'c6.x'))
        for bad in (asm.replace('-1', '1'), asm.replace('c6.x', 'c6.y'),
                    asm.replace('dp3', 'mov r2.z, c9.x\n dp3'), asm+'\n mov r0, v3',
                    asm.replace('mov', 'if b1\n mov'), asm.replace('r2.xyz', 'r2.xy')):
            self.assertIsNone(infected.eye_glow_selection(bad))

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


class BatchTests(unittest.TestCase):
    def test_select_mixed_inputs_and_exact_family(self):
        with tempfile.TemporaryDirectory() as tmp:
            audit_log, keys, candidates = (Path(tmp)/name for name in ('audit.json', 'keys.json', 'gaps.txt'))
            audit_log.write_text(json.dumps({'missing': [['flashlight_ps30', 12, 1]],
                                             'observed': [['flashlight_ps20b', 0, 0]]}))
            keys.write_text(json.dumps([['flashlight_ps30', 12, 1], ['flashlight_extra_vs20', 0, 0]]))
            candidates.write_text('FLASHLIGHT_PS30:12:1\nflashlight_vs20:0:0\n')
            self.assertEqual(migrate.select([], [audit_log, keys, candidates], ['flashlight']),
                             ['flashlight_ps30:12:1', 'flashlight_vs20:0:0'])
            audit_log.write_text('{"missing":[]}')
            self.assertEqual(migrate.select([], [audit_log], []), [])
            for bad in ('{}', '[["test",false,1]]', '["demo:-1:0"]'):
                keys.write_text(bad)
                with self.assertRaises(ValueError):
                    migrate.select([], [keys], [])

    def test_parallel_cache_dedup_and_errors(self):
        def compile_shader(argv, **kwargs):
            Path(argv[argv.index('/Fo')+1]).write_bytes(b'DXBCfixture')
            return migrate.subprocess.CompletedProcess(argv, 0)

        with tempfile.TemporaryDirectory() as tmp, patch.object(migrate.subprocess, 'run', compile_shader):
            programs = ['clearalpha_ps20b', 'debugluxel_ps20b', 'unmapped_vs20']
            def run():
                return migrate.batch(programs, Path(tmp), 'fxc', 'test', None, 3)
            first = run()
            self.assertEqual(first['summary'], dict(selected=3, failed=1, cached=0, compiled=2, distinct_dxbc=1))
            self.assertIn('unmapped_vs20', first['errors'])
            self.assertNotIn('unmapped_vs20', first['candidates'])
            self.assertEqual(run()['summary']['cached'], 2)
            next(Path(tmp).glob('*.cso')).write_bytes(b'corrupted')
            self.assertGreaterEqual(run()['summary']['compiled'], 1)
            self.assertEqual(next(Path(tmp).glob('*.cso')).read_bytes(), b'DXBCfixture')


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
