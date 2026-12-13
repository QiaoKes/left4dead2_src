"""Check the paired shelf measurement geometry and comparison gates."""
import runpy
import tempfile
import unittest
from pathlib import Path

from PIL import Image

MOD = runpy.run_path(str(Path(__file__).resolve().parents[2] / 'scripts/measure-remix-shelf.py'))


class ShelfTests(unittest.TestCase):
    def test_direction_and_paired_delta(self):
        image = Image.new('L', (1280, 720), 30)
        for y in range(394, 414):
            x = 722 - 2 * (y - 400)
            for i in range(6):
                image.putpixel((x+i, y), 10)
                image.putpixel((x-24+i, y), 50)
            image.putpixel((x+6, y), 255)
        before = MOD['strips'](image)
        self.assertEqual(MOD['measure'](before, before)['darkerRows'], 20)
        after = MOD['strips'](Image.new('L', (1280, 720), 45))
        self.assertEqual(MOD['measure'](after, before), dict(dark=45, left=45, leftMinusDark=0,
                         gapChange=-40, darkMAE=35, leftMAE=5, darkerRows=0))

    def test_reject_bad_resolution_and_repeated_runs(self):
        with self.assertRaises(ValueError):
            MOD['strips'](Image.new('L', (640, 360)))
        with self.assertRaises(ValueError):
            MOD['compare'](['0'*10, '1'*10, '1'*10])

    def test_settings_normalize_only_pack_and_run(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)

            def settings(run, extra=''):
                (folder/'args.txt').write_text(f'-dx11quality 3 -nomouse -pbrpackroot "{run}" -testscript vis_{run}.txt')
                (folder/'scenario.txt').write_text(f'mat_force_tonemap_scale 1\njpeg vis_{run}_hotel_shelves 100\n' + extra)
                return MOD['settings'](folder, run)

            self.assertEqual(settings('abc'), settings('def'))
            self.assertNotEqual(settings('abc'), settings('def', 'Test_Wait 1'))
            (folder/'scenario.txt').write_text('mat_force_tonemap_scale 10')
            with self.assertRaises(ValueError):
                MOD['settings'](folder, 'def')


if __name__ == '__main__':
    unittest.main()
