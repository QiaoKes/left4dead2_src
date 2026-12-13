"""Synthetic exact BC4 endpoints. Each mip uses its own authored values."""
import io
import runpy
import struct
import unittest
from pathlib import Path

try:
    codec = runpy.run_path(str(Path(__file__).resolve().parents[2] / 'scripts/remix-orm.py'))
except ModuleNotFoundError as error:
    if error.name not in ('PIL', 'ispc_texcomp'):
        raise
    raise unittest.SkipTest('Install Pillow and ispc_texcomp for offline ORM tests') from error


def bc4(values):
    size = 1 << (len(values)-1)
    data = codec['header'](size, 80, len(values))
    for i, value in enumerate(values):
        data += (bytes([value, 0])+bytes(6)) * max(1, (size >> i)//4)**2
    return data


class OrmTests(unittest.TestCase):
    def test_channel_order_and_authored_mips(self):
        rough, metal = [0, 96, 220], [255, 48, 10]
        data, errors = codec['pack'](bc4(rough), bc4(metal))
        self.assertEqual(len(data), 148+3*16)
        self.assertEqual(len(errors), 3)
        self.assertEqual(struct.unpack_from('<I', data, 128), (98,))
        for i, (g, b) in enumerate(zip(rough, metal)):
            offset = 148+i*16
            wrapped = codec['header'](4 >> i, 98, 1) + data[offset:offset+16]
            with codec['Image'].open(io.BytesIO(wrapped)) as img:
                rgb = img.convert('RGB').getpixel((0, 0))
                for actual, expected in zip(rgb, (255, g, b)):
                    self.assertLessEqual(abs(actual-expected), 2)

    def test_invalid_bc4(self):
        good = bc4([1, 2, 3])
        for bad in [good[:-1], good+b'x', bc4([1, 2, 3, 4])]:
            with self.assertRaises(ValueError):
                codec['pack'](good, bad)
        for offset, value in [(12, 8), (28, 2), (128, 83), (136, 4), (140, 2)]:
            bad = good.copy()
            struct.pack_into('<I', bad, offset, value)
            with self.assertRaises(ValueError):
                codec['read_map'](bad)


if __name__ == '__main__':
    unittest.main()
