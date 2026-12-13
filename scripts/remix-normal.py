"""Offline conversion for reviewed Remix normal_dx_OTH_Normal BC5 textures only.

NVIDIAGameWorks/dxvk-remix 0a93259830fefeae3985f393ce10731fba05c0eb
src/dxvk/shaders/rtx/concept/surface_material/opaque_surface_material_interaction.slangh
uses unsignedOctahedralToHemisphereDirection from utility/packing.slangh.
Recover the authored direction at unit strength. No channel inversion or runtime changes.
"""
import hashlib
import io
import json
import re
import runpy
import struct
import sys
from pathlib import Path

import ispc_texcomp as bc
import numpy as np
from PIL import Image

CODEC = runpy.run_path(str(Path(__file__).with_name('courtyard-dds.py')))


def header(width, height, count):
    data = CODEC['header'](width, 83, count)
    struct.pack_into('<I', data, 12, height)
    struct.pack_into('<I', data, 20, max(4, width) * max(4, height))
    return data


def decode(pixels, octahedral):
    a, b = np.moveaxis(pixels[..., :2].astype(np.float32) / 127.5 - 1, -1, 0)
    if octahedral:
        x, y = (a+b)*0.5, (a-b)*0.5
        z = np.maximum(0, 1 - np.abs(x) - np.abs(y))
    else:
        x, y = a, b
        z = np.sqrt(np.maximum(0, 1 - x*x - y*y))
    return np.stack((x, y, z), axis=-1) / np.sqrt(x*x + y*y + z*z)[..., None]


def unpack(block, width, height):
    with Image.open(io.BytesIO(header(width, height, 1) + block)) as image:
        return np.asarray(image)


def convert(src):
    if (len(src) < 148 or src[:8] != b'DDS |\0\0\0' or src[84:88] != b'DX10' or
            struct.unpack_from('<4I', src, 128) != (83, 3, 0, 1) or
            struct.unpack_from('<I', src, 112)[0] & 0x20fe00):
        raise ValueError('Expected a 2D DX10 BC5_UNORM normal map')
    height, width, _, depth, count = struct.unpack_from('<5I', src, 12)
    if (depth > 1 or any(n < 4 or n > 4096 or n & (n-1) for n in (width, height)) or
            count != max(width, height).bit_length()):
        raise ValueError('Expected power-of-two dimensions with complete mips')
    out = header(width, height, count)
    errors, offset = [], 148
    for level in range(count):
        w, h = max(width >> level, 1), max(height >> level, 1)
        bw, bh = max(w, 4), max(h, 4)
        end = offset + bw*bh
        if end > len(src):
            raise ValueError('Truncated BC5')
        original = unpack(src[offset:end], w, h)
        offset = end
        # Tile only sub-block tails. Never resize or regenerate authored levels.
        xy = np.empty((h, w, 2), dtype=np.uint8)
        for top in range(0, h, 128):
            rows = slice(top, top+128)
            xy[rows] = np.rint((decode(original[rows], True)[..., :2]+1)*127.5)
        packed = np.tile(xy, (bh//h, bw//w, 1)).tobytes()
        block = bc.compress_blocks_bc5(bc.RGBASurface(packed, bw, bh, 2*bw))
        if len(block) != bw*bh:
            raise ValueError('Unexpected BC5 encoder output length')
        result = unpack(block, w, h)
        squared = 0.
        for top in range(0, h, 128):
            rows = slice(top, top+128)
            dot = (decode(original[rows], True) * decode(result[rows], False)).sum(axis=-1)
            squared += np.sum(np.degrees(np.arccos(np.clip(dot, -1, 1)))**2, dtype=np.float64)
        rms = float(np.sqrt(squared / (w*h)))
        if not 0 <= rms <= 5:
            raise ValueError(f'Excessive BC5 normal error at mip {level}: {rms} degrees')
        errors.append(round(rms, 5))
        out.extend(block)
    if offset != len(src):
        raise ValueError('Unexpected BC5 tail')
    return out, errors


def main(run, kind='batch'):
    if not re.fullmatch('[a-z0-9][a-z0-9-]{0,40}', run) or kind not in ('floor', 'batch'):
        raise ValueError('Invalid run name or kind')
    folder = CODEC['PERF'] / f'remix-{kind}-{run}' / 'source'
    if folder.resolve() != folder:
        raise ValueError('Linked output folder')
    report = []
    for row in json.loads((folder / 'normal.json').read_text(encoding='utf-8')):
        file = (folder / row['normal']).resolve(strict=True)
        if (not re.fullmatch('[0-9A-F]{16}', row['hash']) or not file.is_relative_to(folder) or
                not file.name.endswith('_normal_dx_OTH_Normal.n.rtex.dds') or file.stat().st_size > 24*1024*1024):
            raise ValueError('Expected a reviewed Remix OTH normal')
        src = file.read_bytes()
        data, errors = convert(src)
        with (folder / (row['hash']+'-normal.dds')).open('xb') as dest:
            dest.write(data)
        report.append(dict(**row, inputSha256=hashlib.sha256(src).hexdigest(),
                           sha256=hashlib.sha256(data).hexdigest(), rmseDegreesByMip=errors))
    with (folder / 'normal-report.json').open('x', encoding='utf-8') as dest:
        json.dump(report, dest, indent=2)
        dest.write('\n')


if __name__ == '__main__':
    main(*sys.argv[1:])
