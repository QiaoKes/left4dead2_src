import runpy
import sys
import tempfile
import unittest
from pathlib import Path

scripts = Path(__file__).resolve().parents[2] / 'scripts'
sys.path.insert(0, str(scripts))
check = runpy.run_path(str(scripts / 'check-shader-pairs.py'))['check']


class ShaderPairs(unittest.TestCase):
    def test_masks_registers_and_missing_keys(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            table = folder/'table.h'
            table.write_text('{true, "v", 4, 0, {vs, data}},\n{false, "p", 0, 2, {ps, data}},\n')
            (folder/'vs.h').write_text('// Output signature:\n// SV_Position 0 xyzw 0 POS float xyzw\n'
                                        '// TEXCOORD 0 xyz 1 NONE float xyz\n')
            (folder/'ps.h').write_text('// Input signature:\n// TEXCOORD 0 xyzw 1 NONE float xy\n'
                                        '// TEXCOORD 1 xyzw 2 NONE float\n')
            log = folder/'console.log'
            entry = 'DX11: failed test pass 0/1, VS v[4,-1] PS p[0,2], format 1\n'
            log.write_text(entry * 2 + entry.replace('0,2', '0,3'))
            report = check(table, [log])
            self.assertEqual((report['count'], report['failed']), (2, 1))
            self.assertEqual(report['pairs'][1]['errors'], ['PS'])
            for register, components in ((1, 'w'), (2, 'xy')):
                path = folder/f'ps{register}.h'
                path.write_text(f'// Input signature:\n// TEXCOORD 0 xyzw {register} NONE float {components}\n')
                table.write_text(table.read_text().replace('{ps,', '{'+path.stem+',').replace('{ps1,', '{'+path.stem+','))
                self.assertEqual(check(table, [log])['pairs'][0]['errors'], ['TEXCOORD0'])


if __name__ == '__main__':
    unittest.main()
