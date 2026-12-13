"""Recover only the original tile SSBump reflection normal. No invented detail."""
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
# ShadeWorld in shaderapidx11/world.hlsl uses mul(rawRGB, basis).
BASIS = np.array([[.8164966, 0, .5773503], [-.4082483, .7071068, .5773503],
                  [-.4082483, -.7071068, .5773503]], dtype=np.float64)


def directions(rgb):
    v = rgb.astype(np.float64) @ BASIS
    norm = np.linalg.norm(v, axis=-1, keepdims=True)
    if np.any(norm < 1e-9):
        raise ValueError('Undefined SSBump direction')
    return v / norm


def reflection_mask(alpha):
    # c1-tile.cjs checks all three tint channels against the stock VMT.
    # PbrReflectionMask saturates tint * source.a, before probe sampling.
    mask = alpha.astype(np.float64) * (.125 / 255)
    return dict(alphaSha256=hashlib.sha256(alpha.tobytes()).hexdigest(),
                distinctAlpha=int(np.unique(alpha).size),
                zeroTexels=int(np.count_nonzero(alpha == 0)),
                opaqueTexels=int(np.count_nonzero(alpha == 255)),
                mean=round(float(mask.mean()), 9),
                # The mean minimizes RMS error over all constant masks.
                constantRms=round(float(mask.std()), 9))


def convert_level(block, n):
    if n < 1 or n > 512 or n & (n-1) or len(block) != max(4, n)**2:
        raise ValueError('Invalid DXT5 level')
    with Image.open(io.BytesIO(CODEC['header'](n, 77, 1) + block)) as image:
        rgba = np.array(image)
    normal = directions(rgba[..., :3])
    xy = np.rint((normal[..., :2]+1)*127.5).astype(np.uint8)
    encoded = CODEC['encode'](Image.fromarray(xy), 'normal')
    with Image.open(io.BytesIO(CODEC['header'](n, 83, 1) + encoded)) as image:
        uv = np.asarray(image)[..., :2].astype(np.float64)/127.5-1
    z = np.sqrt(np.maximum(0, 1-(uv*uv).sum(axis=-1)))
    unpacked = np.dstack((uv, z))
    unpacked /= np.linalg.norm(unpacked, axis=-1, keepdims=True)
    angle = np.degrees(np.arccos(np.clip((normal*unpacked).sum(axis=-1), -1, 1)))
    rms = float(np.sqrt((angle*angle).mean()))
    if not 0 <= rms <= 2:
        raise ValueError('Excessive BC5 angular error')
    return encoded, dict(width=n, rmsDegrees=round(rms, 6), maxDegrees=round(float(angle.max()), 6),
                         alphaRange=[int(rgba[..., 3].min()), int(rgba[..., 3].max())],
                         reflectionMask=reflection_mask(rgba[..., 3]))


def convert(data):
    if (len(data) != 349784 or zlib.crc32(data) != 0x9fa6cd60 or
            struct.unpack_from('<IIIHHIH', data, 4) != (7, 4, 104, 512, 512, 0x08002000, 1) or
            struct.unpack_from('<IB', data, 52) != (15, 10)):
        raise ValueError('Expected stock tile_mall_floor00_height-ssbump.vtf')
    levels = list(LEVELS(data))
    if [row[0] for row in levels] != list(range(9, -1, -1)):
        raise ValueError('Incomplete SSBump mip chain')
    output = CODEC['header'](512, 83, 10)
    stats = []
    for mip, w, h, fmt, pixels in reversed(levels):
        encoded, row = convert_level(bytes(pixels), w)
        output.extend(encoded)
        stats.append(dict(mip=mip, **row))
    return output, stats


def main(run):
    if not re.fullmatch('[a-z0-9][a-z0-9-]{0,35}', run):
        raise ValueError('Invalid run')
    root = CODEC['PERF'] / ('c1-tile-'+run)
    if root.resolve(strict=True) != root:
        raise ValueError('Linked output path')
    data = sys.stdin.buffer.read(349785)
    dds, levels = convert(data)
    with (root/'normal.dds').open('xb') as output:
        output.write(dds)
    print(json.dumps(dict(inputSha256=hashlib.sha256(data).hexdigest(),
                          sha256=hashlib.sha256(dds).hexdigest(), levels=levels)))


if __name__ == '__main__':
    main(*sys.argv[1:])
