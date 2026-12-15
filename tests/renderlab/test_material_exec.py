"""Offline selector checks. No game installation or runtime DLLs required."""
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'scripts'))
import material_exec as me


class MaterialExecTests(unittest.TestCase):
    def test_alias_does_not_bypass_dynamic_key(self):
        vcs = {'p': {'aliases': {'10': 20}, 'groups': {'20': [2]}}}
        self.assertEqual(me.classify(('p', 10, 2), vcs), 'present')
        self.assertEqual(me.classify(('p', 10, 3), vcs), 'absent')
        self.assertEqual(me.classify(('q', 10, 2), vcs), 'unknown')

    def test_vtf_flags_override_vmt_detail(self):
        params = {'$detail': r'Materials\stone.VTF', '$bumpmap': 'normal'}
        rows = list(me.fixtures('world', params, flags={'stone': 0x08000000}))
        index = 1 + me.FIELDS['world'].index('nDetailBlendMode')
        self.assertEqual({r[index] for r in rows}, {10, 12})

    def test_unrecognized_source_rejected(self):
        with self.assertRaises(ValueError):
            me.selector('DECLARE_STATIC_VERTEX_SHADER( foo );', 'foo', 'VERTEX', 'STATIC')

    def test_repeat_selector_must_agree(self):
        block = 'DECLARE_STATIC_VERTEX_SHADER( foo ); f(0); SET_STATIC_VERTEX_SHADER( foo );'
        self.assertIn('f(0)', me.selector(block + block, 'foo', 'VERTEX', 'STATIC'))
        with self.assertRaises(ValueError):
            me.selector(block + block.replace('f(0)', 'f(1)'), 'foo', 'VERTEX', 'STATIC')

    def test_subrect_uses_map_page_and_rejects_cycles(self):
        child = dict(shader='subrect', params={'$material': r'Materials\Decals\page.vmt'})
        inventory = dict(materials={'decals/page': dict(shader='sky', params={}), 'sub': child,
                                    'bad': dict(shader='subrect', params={'$material': 'bad'}),
                                    'missing': dict(shader='subrect', params={})},
                         maps={'m': {'overrides': {'decals/page': dict(shader='sprite', params={}), 'sub': child}}})
        origins = {}
        _, counts, excluded = me.profiles(inventory, {}, origins=origins)
        self.assertEqual(counts['subrect'], 2)
        self.assertEqual(excluded, {'subrect/cycle': 1, 'subrect/missing': 1})
        self.assertEqual(origins['sky', (0,)], {'decals/page', 'sub'})
        self.assertTrue(all('m:sub' in v for (f, _), v in origins.items() if f == 'sprite'))

    def test_explicit_and_fallback_paths_are_separate(self):
        inventory = dict(materials={
            'fx': dict(shader='screenspace_general', params={'$pixshader': 'haloadd_ps20', '$vertexcolor': '1'}),
            'unsupported': dict(shader='sample4x4', params={'$pixshader': '../missing'}),
            'old': dict(shader='debugfbtexture', params={}),
        }, maps={})
        direct, fallback = {}, {}
        _, _, excluded = me.profiles(inventory, {}, direct=direct, fallback=fallback)
        self.assertIn((('screenspaceeffect_vs20', 1, 0), ('haloadd_ps20b', 0, 0)), direct)
        self.assertEqual(fallback, {'old': 'debugfbtexture'})
        self.assertEqual(excluded, {'sample4x4/direct': 1})

    def test_editor_preview_requires_projector_varyings(self):
        inventory = dict(materials={
            'addlight': dict(shader='screenspace_general', params={'$pixshader': 'lpreview1_ps20'}),
            'sample': dict(shader='screenspace_general', params={'$pixshader': 'lpreview_output_ps20'}),
        }, maps={})
        direct, incompatible = {}, {}
        me.profiles(inventory, {}, direct=direct, incompatible=incompatible)
        self.assertEqual(set(incompatible), {'addlight'})
        self.assertEqual({ps[0] for vs, ps in direct}, {'lpreview_output_ps20b'})

    def test_decal_vertex_alpha_requires_vertex_color(self):
        for color in ('0', '1'):
            profiles = list(me.fixtures('decalmodulate', {'$vertexalpha': '1', '$vertexcolor': color}))
            self.assertEqual({row[1] for row in profiles}, {bool(int(color))})
            self.assertEqual(len(profiles), 4)

    @unittest.skipUnless(sys.platform == 'win32', 'requires MSVC')
    def test_production_indices_and_invalid_combo(self):
        inventory = dict(materials={
            'window': dict(shader='windowimposter', params={}),
            'zombie': dict(shader='infected', params={'$detail': 'blood', '$halflambert': '1'}),
            'sky': dict(shader='sky', params={}),
            'hdr': dict(shader='sky', params={'$hdrcompressedtexture': 'clouds'}),
            'glass': dict(shader='shatteredglass', params={'$envmap': 'env', '$envmapmask': 'mask'}),
            'decal': dict(shader='decalmodulate', params={'$vertexcolor': '1', '$vertexalpha': '1'}),
            'shadow': dict(shader='shadow', params={'$blobbyshadows': '1'}),
            'deferred': dict(shader='shadow', params={'$deferredshadows': '1'}),
            'unsupported': dict(shader='unknown', params={}),
            'rope': dict(shader='splinerope', params={}),
            'black': dict(shader='black', params={}),
            'screen': dict(shader='unlittwotexture', params={}),
            'bad': dict(shader='vertexlitgeneric', params={
                '$bumpmap': 'normal', '$detail': 'stone', '$detailblendmode': '7'}),
        }, maps={'a': {'overrides': {'wall': dict(shader='lightmappedgeneric', params={})}}})
        inputs, _, excluded = me.profiles(inventory, {})
        self.assertEqual(excluded, {'unknown': 1})
        with tempfile.TemporaryDirectory() as temp:
            examples, rejected, pairs = me.execute(me.compile_executor(Path(temp)), inputs)
        self.assertTrue(any(v[0] == 'infected_vs30' and p[0] == 'infected_ps30' for v, p in pairs))
        self.assertIn((('sky_vs20', 0, 0), ('sky_hdr_compressed_rgbs_ps20b', 0, 0)), pairs)
        self.assertIn((('sky_vs20', 0, 0), ('sky_ps20b', 0, 0)), pairs)
        self.assertIn((('decalmodulate_vs30', 20, 0), ('decalmodulate_ps30', 1, 0)), pairs)
        self.assertEqual({p[1] for v, p in pairs if v == ('shatteredglass_vs20', 5, 0)}, {5, 21, 37})
        self.assertTrue({'shadow', 'rope', 'black', 'screen'} <= set(pairs.values()))
        self.assertNotIn('bad', pairs.values())
        self.assertTrue(rejected)
        self.assertEqual({r['material'] for r in rejected}, {'bad', 'deferred'})
        self.assertIn(('windowimposter_vs20', 1, 0), examples)
        self.assertIn(('infected_ps30', 60, 2), examples)
        self.assertIn(('infected_vs30', 16, 1), examples)
        self.assertEqual(examples['lightmappedgeneric_vs20', 32768, 1]['material'], 'a:wall')
        self.assertIn(('lightmappedgeneric_vs20', 0, 1), examples)


if __name__ == '__main__':
    unittest.main()
