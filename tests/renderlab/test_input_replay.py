import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2]/'scripts'))
import input_replay as replay
import sequence_replay as sequence
import infected_sequence


class InputReplay(unittest.TestCase):
    def test_intermediate_error_survives_final_overwrite(self):
        folder = self.trace.parent/'0'
        for api, red in [('dx9', 12), ('dx11', 14)]:
            (folder/api).mkdir(parents=True)
            pixel = [red, 1, 3, 255] if api == 'dx11' else [3, 1, red, 255]
            (folder/api/'0-color.raw').write_bytes(bytes(pixel))
            (folder/api/'1-color.raw').write_bytes(bytes(4))
        outputs = [(14, folder, 1)]
        rows = {14: [self.row, dict(self.row, draw=3)]}
        found = sequence.first_draw_error(outputs, rows, (1, 1), 1)
        self.assertEqual((found['draw'], found['spatial']['peak']), (2, 2))
        self.assertIsNone(sequence.first_draw_error(outputs, rows, (1, 1), 2))

    def test_sequence_rejects_missing_or_reordered_draws(self):
        for frame in (14, 16):
            with self.subTest(frame=frame):
                rows = [dict(self.row, frame=f, inputs={'rgba': '00000000'}) for f in [14, frame]]
                self.trace.write_text(''.join(json.dumps(r)+'\n' for r in rows))
                with self.assertRaises(ValueError):
                    sequence.read_frames(self.trace, 2)
                with self.assertRaises(ValueError):
                    infected_sequence.select(self.trace, 'test_quad', 0, 2)

    def test_sequence_texture_reference(self):
        for owner in ([14, 2], [14, 3]):
            rows = [dict(self.row, inputs={'rgba': '00000000'}),
                    dict(self.row, frame=15, inputs={'rgba': owner})]
            self.trace.write_text(''.join(json.dumps(r)+'\n' for r in rows))
            if owner == [14, 2]:
                self.assertEqual(sequence.read_frames(self.trace, 2)[15][0]['inputs']['rgba'], '00000000')
            else:
                with self.assertRaises(ValueError):
                    sequence.read_frames(self.trace, 2)

    def test_temporal_error_spans_batches(self):
        outputs = []
        for i, value in enumerate((99, 101)):
            folder = self.trace.parent/str(i)
            for api in ('dx9', 'dx11'):
                (folder/api).mkdir(parents=True)
                (folder/api/'0-color.raw').write_bytes(bytes([100 if api == 'dx9' else value])*4)
            (folder/'dx11/0-depth.raw').write_bytes(bytes(4))
            outputs.append((i, folder, 0))
        frames = list(sequence.compare(outputs, [1, 1], 1))
        self.assertEqual(frames[1]['spatial']['pixels'], 0)
        self.assertEqual(frames[1]['temporal']['peak'], 2)
        self.assertEqual(frames[1]['temporal']['bounds'], [0, 0, 0, 0])

    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = Path(temp.name)
        self.trace, self.side = root/'dx9.jsonl', root/'inputs.json'
        base = Path(__file__).parent/'fixtures'
        self.quad = json.loads((base/'unlit_quad.json').read_text())
        q = self.quad
        self.row = dict(version=1, api='dx9', frame=14, draw=2, pass_=0, passes=1, material='test_quad',
                        vs=q['vs'], ps=q['ps'], primitive=2, format='80205', vertices=4, indices=6,
                        base=0, first=0, viewport=[0, 0, 48, 24], target='@default', depth='@default',
                        depthFunc=2, depthWrite=1, bias=0, alphaFunc=0, alphaRef=0, writeMask=15,
                        cull=0, srgbWrite=0, samplerMask=1, srgbRead=0, blend=[0]*6, scissor=[0]*5,
                        stencil=[0]*8, textures={'0': ['checker', 2, 2]}, samplers={'0':[0, 3, 3, 3, 1, 1, 0, 1]},
                        vc=replay.constants(q['vc'], 256).hex(), pc=replay.constants(q['pc'], 224).hex())
        self.row['pass'] = self.row.pop('pass_')
        self.inputs = dict(frame=14, draw=2, size=q['size'], vertices=q['vertices'], indices=q['indices'],
                           texture=['checker', 2, 2], rgba=q['textures']['checker'][2], mips=1,
                           clearRGBA=[0]*4, clearDepth=1, clearStencil=0)

    def save(self):
        self.trace.write_text(json.dumps(self.row)+'\n')
        self.inputs['traceSHA256'] = hashlib.sha256(self.trace.read_bytes()).hexdigest()
        self.side.write_text(json.dumps(self.inputs))

    @patch.object(replay, 'program', return_value=b'placeholder')
    def test_recreate_single_draw_inputs(self, _):
        self.save()
        fixture = replay.from_trace(self.trace, 14, 2, self.side)
        expected = {**self.quad, 'passes': self.quad['passes'][:1]}
        self.assertEqual(replay.packet(fixture, None), replay.packet(expected, None))

    def test_require_matching_geometry_and_texture(self):
        self.save()
        with self.assertRaisesRegex(ValueError, 'geometry'):
            replay.from_trace(self.trace, 14, 2, None)
        self.trace.write_text(self.trace.read_text().replace('test_quad', 'other'))
        with self.assertRaisesRegex(ValueError, 'different trace'):
            replay.from_trace(self.trace, 14, 2, self.side)
        self.inputs['vertices'].pop()
        self.save()
        with self.assertRaisesRegex(ValueError, 'geometry size'):
            replay.from_trace(self.trace, 14, 2, self.side)

    def test_refuse_unrepresentable_state(self):
        self.row['cull'] = 1
        self.save()
        with self.assertRaisesRegex(ValueError, 'cull'):
            replay.from_trace(self.trace, 14, 2, self.side)

    def test_capture_fixed_state(self):
        self.row.update(srgbWrite=1, srgbRead=1, first=318, depthWrite=0, depthFunc=0, writeMask=7,
                        stencil=[1, 7, 1, 1, 3, 254, 255, 255])
        self.save()
        draw = replay.from_trace(self.trace, 14, 2, self.side)['passes'][0]
        for key in ('srgbRead', 'srgbWrite', 'depthWrite', 'depthFunc', 'first', 'writeMask', 'stencil'):
            self.assertEqual(draw[key], self.row[key])

    def test_reject_invalid_fixed_state(self):
        for fields in [dict(first=-1), dict(writeMask=1), dict(depthFunc=9), dict(address=[2, 3]),
                       dict(stencil=[1, 8, 1, 1, 3, 256, 255, 255]), dict(srgbWrite=2)]:
            with self.assertRaises(ValueError):
                replay.fixed_state(fields)

    def test_menu_probe_requires_contiguous_offsets_and_font_format_pair(self):
        root = self.trace.parent
        for api in ('dx9', 'dx11'):
            (root/api).mkdir()
        def write(api, first, fmt):
            row = dict(self.row, api=api, material='__fontpage')
            row['samplers'] = {'0': [fmt, 3, 3, 3, 1, 1, 0, 1]}
            (root/api/f'render-{api}.jsonl').write_text(json.dumps(row)+'\n'+
                json.dumps(dict(row, first=first, draw=3))+'\n')
        write('dx9', 6, 0)
        write('dx11', 0, 12)
        fixture = replay.menu_probes(root)
        self.assertEqual([0, 6], [p['first'] for p in fixture['passes']])
        self.assertTrue(all(p['bgra'] for p in fixture['passes']))
        write('dx9', 7, 0)
        with self.assertRaisesRegex(ValueError, 'offset'):
            replay.menu_probes(root)
        write('dx9', 6, 0)
        write('dx11', 0, 13)
        with self.assertRaisesRegex(ValueError, 'sampler'):
            replay.menu_probes(root)

    def test_register_overflow_overlap_and_nonfinite(self):
        for block in ({'1': [1]*4}, {'0': [1]*4, '00': [1]*4}, {'0': [float('nan')]*4}):
            with self.assertRaises(ValueError):
                replay.constants(block, 1)

    @patch.object(replay, 'program', return_value=b'placeholder')
    def test_reject_invalid_mesh_and_rgba(self, _):
        self.quad['indices'][2] = 4
        with self.assertRaisesRegex(ValueError, 'triangle'):
            replay.packet(self.quad, None)
        self.quad['textures']['checker'][2] = 'ff'
        with self.assertRaisesRegex(ValueError, 'RGBA8'):
            replay.packet(self.quad, None)


if __name__ == '__main__':
    unittest.main()
