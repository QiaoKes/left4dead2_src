from pathlib import Path
import runpy
import struct
import sys
import tempfile
import unittest
from zlib import crc32

scripts = Path(__file__).resolve().parents[2] / 'scripts'
sys.path.insert(0, str(scripts))
try:
    probe = runpy.run_path(str(scripts / 'mod-pose.py'))
finally:
    sys.path.pop(0)


def model():
    blob = bytearray(512 + 216 + 92)
    struct.pack_into('<4sI', blob, 0, b'IDST', 49)
    struct.pack_into('<I', blob, 76, len(blob))
    struct.pack_into('<ii', blob, 156, 1, 512)
    struct.pack_into('<ii', blob, 240, 1, 728)
    struct.pack_into('<i', blob, 516, -1)
    struct.pack_into('<7f', blob, 544, 1, 2, 3, 0, 0, 0, -1)
    struct.pack_into('<I', blob, 672, 0x400)
    struct.pack_into('<Ii12f', blob, 732, 0x10000, 0, 1,0,0,7,0,1,0,8,0,0,1,9)
    return blob


class ModPose(unittest.TestCase):
    def test_loose_and_single_file_vpk(self):
        data = model()
        with tempfile.TemporaryDirectory() as temp:
            base = Path(temp)
            mdl, vpk, path = base/'custom.mdl', base/'mod.vpk', base/'cases.pose'
            mdl.write_bytes(data)
            tree = (b'mdl\0models/test\0custom\0' +
                    struct.pack('<IHHIIH', crc32(data), 0, 32767, 0, len(data), 65535) + b'\0\0\0')
            vpk.write_bytes(struct.pack('<III', 0x55aa1234, 1, len(tree)) + tree + data)
            for source in (mdl, vpk):
                self.assertEqual(probe['write_cases'](source, path, ['*.mdl']), (1,1,1))
                rows = path.read_text().splitlines()
                self.assertEqual(rows[2], '-1 1024 1.0 2.0 3.0 16384 16384 49152')
                self.assertEqual(rows[3].split()[:2], ['0','65536'])
            with self.assertRaises(ValueError):
                probe['write_cases'](vpk, path, ['unknown/*'])
            self.assertEqual(rows, path.read_text().splitlines())
            self.assertEqual(data, mdl.read_bytes())

    def test_rejects_invalid_skeleton_and_bounds(self):
        for offset, invalid in [(76, 512), (156, 129), (160, -1), (516, 0), (736, 1)]:
            data = model()
            struct.pack_into('<i', data, offset, invalid)
            with self.subTest(offset=offset), self.assertRaises(ValueError):
                probe['extract'](data)
