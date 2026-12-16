import json
from pathlib import Path
import runpy
import tempfile
import unittest

import numpy as np
from PIL import Image


HERE = Path(__file__).resolve().parent
tool = runpy.run_path(str(HERE.parents[1]/'scripts/material_pair.py'))
sample = runpy.run_path(str(HERE/'test_render_capture.py'))['sample']


class MaterialPair(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        for index, api in enumerate(('dx9', 'dx11')):
            folder = self.root/api
            folder.mkdir()
            (folder/'console.log').write_text('setpos 0 0 1;setang 2 3 4\n')
            row = sample(api, index, 3)
            row.update(viewport=[0, 0, 8, 8], scissor=[1, 0, index, 8, 7+index])
            (folder/f'render-{api}.jsonl').write_text(json.dumps(row)+'\n')
            for offset, name in enumerate(('wall', 'wall_repeat')):
                image = np.full((8, 8, 3), 20+index+offset*2, dtype=np.uint8)
                image[:, :4] += 50
                Image.fromarray(image).save(folder/f'{name}.jpg', quality=100)

    def check(self):
        return tool['review'](self.root, 'vgui_white', 'wall', [2, 1, 6, 7])

    def test_cross_and_repeat_samples_are_independent(self):
        result = self.check()
        data = result['comparison']
        self.assertEqual(data['pixels'], 24)
        self.assertEqual(data['cross']['mean'], 1)
        self.assertEqual(data['dx11Repeat']['mean'], 2)
        self.assertEqual(result['draws'][0]['scissorDifference']['pixels'], 16)
        self.assertEqual(result['draws'][0]['scissorPixelsInRegion'], 0)

    def test_reject_camera_drift(self):
        (self.root/'dx11/console.log').write_text('setpos 0 0 12;setang 2 3 4\n')
        with self.assertRaisesRegex(ValueError, 'camera'):
            self.check()

    def test_reject_geometry_mismatch(self):
        path = self.root/'dx11/render-dx11.jsonl'
        row = json.loads(path.read_text())
        row['indices'] += 1
        path.write_text(json.dumps(row)+'\n')
        with self.assertRaisesRegex(ValueError, 'geometry'):
            self.check()

    def test_register_bits_and_unavailable_tail(self):
        result = tool['constants']('00'*16, '00'*15+'80'+'ff'*16)
        self.assertEqual(result, dict(counts=[1, 2], changed=[0]))

    def test_invalid_bounds(self):
        for box in ([-1, 0, 2, 2], [2, 1, 2, 5], [1, 1, 9, 8]):
            with self.assertRaises(ValueError):
                tool['rectangle']((8, 8), box)
