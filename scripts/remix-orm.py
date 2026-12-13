"""Offline BC4 roughness + BC4 metalness -> BC7 ORM, without regenerating mips."""
import hashlib
import io
import json
import re
import runpy
import struct
import sys
from pathlib import Path

from PIL import Image, ImageChops, ImageStat

CODEC = runpy.run_path(str(Path(__file__).with_name('courtyard-dds.py')))
header, encode = CODEC['header'], CODEC['encode']


def read_map(src):
    if len(src) < 148 or src[:8] != b'DDS |\0\0\0' or src[84:88] != b'DX10':
        raise ValueError('Expected DX10 DDS')
    height, size, _, depth, count = struct.unpack_from('<5I', src, 12)
    if (height != size or not 4 <= size <= 4096 or size & (size-1) or depth > 1 or
            count != size.bit_length() or struct.unpack_from('<4I', src, 128) != (80, 3, 0, 1)):
        raise ValueError('Expected square 2D BC4 with a complete mip chain')
    start = 148
    mips = []
    for i in range(count):
        n = size >> i
        end = start + max(4, n)**2 // 2
        if end > len(src):
            raise ValueError('Truncated BC4')
        with Image.open(io.BytesIO(header(n, 80, 1) + src[start:end])) as img:
            mips.append(img.getchannel(0))
        start = end
    if start != len(src):
        raise ValueError('Unexpected BC4 tail')
    return mips


def pack(roughness, metal):
    r, m = read_map(roughness), read_map(metal)
    if len(r) != len(m):
        raise ValueError('Mismatched BC4 sizes')
    out = header(r[0].width, 98, len(r))
    errors = []
    for g, b in zip(r, m):
        white = Image.new('L', g.size, 255)
        orm = Image.merge('RGBA', (white, g, b, white))
        block = encode(orm, 'orm')
        with Image.open(io.BytesIO(header(g.width, 98, 1) + block)) as img:
            diff = ImageChops.difference(orm.convert('RGB'), img.convert('RGB'))
            rms = ImageStat.Stat(diff).rms
            if max(rms) > 10:
                raise ValueError(f'Excessive ORM error: {rms}')
            errors.append([round(v, 5) for v in rms])
        out += block
    return out, errors


def main(run):
    if not re.fullmatch('[a-z0-9][a-z0-9-]{0,35}', run):
        raise ValueError('Invalid run name')
    folder = CODEC['PERF'] / ('remix-batch-' + run) / 'source'
    if folder.resolve() != folder:
        raise ValueError('Linked output folder')
    report = []
    for row in json.loads((folder / 'orm.json').read_text(encoding='utf-8')):
        if not re.fullmatch('[0-9A-F]{16}', row['hash']):
            raise ValueError('Invalid material ID')
        def read(name):
            file = (folder / row[name]).resolve(strict=True)
            if not file.is_relative_to(folder) or file.stat().st_size > 16*1024*1024:
                raise ValueError('Invalid map path or size')
            return file.read_bytes()
        data, error = pack(read('roughness'), read('metal'))
        with (folder / (row['hash']+'.dds')).open('xb') as file:
            file.write(data)
        report.append(dict(**row, sha256=hashlib.sha256(data).hexdigest(), rmse8ByMip=error))
    (folder / 'orm-report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')


if __name__ == '__main__':
    main(sys.argv[1])
