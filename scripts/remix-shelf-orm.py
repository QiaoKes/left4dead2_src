"""Re-encode every authored shelf ORM mip with one optional constant channel."""
import hashlib
import io
import json
import runpy
from pathlib import Path

import numpy as np
from PIL import Image

CODEC = runpy.run_path(str(Path(__file__).with_name('courtyard-dds.py')))
PERF = CODEC['PERF']
INPUT = 'cdecf526252f7e06eca8766bb7a31f2859b866bbef4bc69e29f368b851536190'
MODES = {'recode': None, 'ao': (0, 255), 'roughness': (1, 128), 'metallic': (2, 0)}


def decode(block, size):
    if len(block) != max(4, size)**2:
        raise ValueError('Invalid BC7 mip size')
    with Image.open(io.BytesIO(CODEC['header'](size, 98, 1) + block)) as image:
        return np.array(image.convert('RGBA'))


def rms(a, b):
    delta = a[..., :3].astype(float) - b[..., :3]
    return np.sqrt((delta**2).mean(axis=(0, 1))).round(6).tolist()


def encode_level(block, size):
    source = decode(block, size)
    encoded, stats = {}, {}
    for mode, change in MODES.items():
        pixels = source.copy()
        if change:
            channel, value = change
            pixels[..., channel] = value
        result = CODEC['encode'](Image.fromarray(pixels), 'orm')
        decoded = decode(result, size)
        if mode == 'recode':
            reference = decoded
        error = rms(decoded, pixels)
        if max(error) > 10:
            raise ValueError(f'Excessive BC7 error at {size} in {mode}: {error}')
        encoded[mode] = result
        stats[mode] = dict(rms8=error, versusRecodeRms8=rms(decoded, reference),
                           range8=[[int(c.min()), int(c.max())] for c in np.moveaxis(decoded[..., :3], 2, 0)])
    return encoded, stats


def convert(data):
    if hashlib.sha256(data).hexdigest() != INPUT or data[:148] != CODEC['header'](1024, 98, 11):
        raise ValueError('Expected the reviewed m2-xy shelf BC7 ORM')
    output = {mode: bytearray(data[:148]) for mode in MODES}
    levels = []
    start = 148
    for mip in range(11):
        size = 1024 >> mip
        end = start + max(4, size)**2
        encoded, stats = encode_level(data[start:end], size)
        levels.append(dict(mip=mip, size=size, **stats))
        for mode, result in encoded.items():
            output[mode].extend(result)
        start = end
    if start != len(data):
        raise ValueError('Unexpected mip tail')
    return output, levels


def main():
    source = PERF / 'remix-props-m2-xy/local' / (INPUT + '.dds')
    folder = PERF / 'remix-shelf-orm-v1'
    if source.resolve(strict=True) != source or folder.resolve() != folder:
        raise ValueError('Linked shelf directory')
    output, levels = convert(source.read_bytes())
    folder.mkdir()
    work = folder / 'source'
    work.mkdir()
    hashes = {}
    for mode, result in output.items():
        hashes[mode] = hashlib.sha256(result).hexdigest()
        (work / (mode + '.dds')).write_bytes(result)
    report = dict(input=INPUT, codec=CODEC['bc'].__version__, profile='slow', channels=MODES,
                  outputs=hashes, levels=levels)
    (folder / 'encode.json').write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(hashes, indent=2))


if __name__ == '__main__':
    main()
