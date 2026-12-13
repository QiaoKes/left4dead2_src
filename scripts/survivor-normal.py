"""Preserve Source model XY at every authored mip. No flip, resize or mask synthesis."""
import hashlib
import io
import json
import re
import runpy
import struct
import sys
import zlib
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
CODEC = runpy.run_path(str(HERE / 'courtyard-dds.py'))
LEVELS = runpy.run_path(str(HERE / 'remix-hashes.py'))['levels']
DECODE = runpy.run_path(str(HERE / 'remix-normal.py'))['decode']
CHECKED = {'5469493a', '3fe275df', 'c9e0283a', 'a80527a7'}


def convert_level(block, n):
    if not 1 <= n <= 2048 or n & (n-1) or len(block) != max(4, n)**2:
        raise ValueError('Invalid DXT5 mip')
    with Image.open(io.BytesIO(CODEC['header'](n, 77, 1) + block)) as image:
        original = np.array(image)
        encoded = CODEC['encode'](image, 'normal')
    with Image.open(io.BytesIO(CODEC['header'](n, 83, 1) + encoded)) as image:
        decoded = np.array(image)
    squared = 0.
    for top in range(0, n, 128):
        rows = slice(top, top+128)
        # ModelPS uses RG and reconstructs Z. Alpha controls legacy Phong only.
        dot = (DECODE(original[rows], False) * DECODE(decoded[rows], False)).sum(axis=-1)
        squared += np.sum(np.degrees(np.arccos(np.clip(dot, -1, 1)))**2, dtype=np.float64)
    rms = float(np.sqrt(squared / (n*n)))
    if not 0 <= rms <= 2:
        raise ValueError(f'Excessive BC5 error at {n}: {rms}')
    return encoded, round(rms, 6)


def convert(data, crc):
    if (crc not in CHECKED or len(data) != 5592672 or zlib.crc32(data) != int(crc, 16) or
            struct.unpack_from('<IIIHHIH', data, 4) != (7, 4, 112, 2048, 2048, 0x2080, 1) or
            struct.unpack_from('<IB', data, 52) != (15, 12)):
        raise ValueError('Expected a reviewed survivor body normal')
    levels = list(LEVELS(data))
    if [row[0] for row in levels] != list(range(11, -1, -1)):
        raise ValueError('Incomplete normal chain')
    out = CODEC['header'](2048, 83, 12)
    errors = []
    for mip, w, h, fmt, pixels in reversed(levels):
        encoded, error = convert_level(bytes(pixels), w)
        out.extend(encoded)
        errors.append(error)
    return out, errors


def main(run, crc):
    if not re.fullmatch('[a-z0-9][a-z0-9-]{0,35}', run):
        raise ValueError('Invalid run')
    root = CODEC['PERF'] / ('survivor-pbr-'+run)
    if root.resolve(strict=True) != root:
        raise ValueError('Linked output path')
    data = sys.stdin.buffer.read(5592673)
    dds, errors = convert(data, crc)
    with (root/(crc+'.dds')).open('xb') as output:
        output.write(dds)
    print(json.dumps(dict(inputSha256=hashlib.sha256(data).hexdigest(),
                          sha256=hashlib.sha256(dds).hexdigest(), rmsDegrees=errors)))


if __name__ == '__main__':
    main(*sys.argv[1:])
