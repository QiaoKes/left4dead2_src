"""Read-only evidence for the four excluded hotel props and archived A/B captures."""
import json
import runpy
import subprocess
import zlib
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
SCAN = runpy.run_path(str(HERE / 'remix-hashes.py'))
COMPARE = runpy.run_path(str(HERE / 'remix-compare.py'))
PERF = SCAN['PERF']


def band(image, x, y, width):
    if (image.size != (1280, 720) or not len(x) or len(x) != len(y) or width <= 0 or
            min(x) < 0 or min(y) < 0 or max(x) + width > image.width or max(y) >= image.height):
        raise ValueError('Invalid strip or capture size')
    rgb = np.asarray(image.convert('RGB'), dtype=float)[y[:, None], x[:, None] + np.arange(width)]
    return np.round(rgb.mean(axis=(0, 1)), 2).tolist()


def capture(run):
    folder = PERF / ('remix_batch-vis_' + run)
    with Image.open(folder / 'hotel_shelves.jpg') as shelf:
        # Two parallel strips on the right shelf, clear of the upright and bottle.
        y = np.arange(394, 414)
        x = 722 - 2 * (y - 400)
        gray = shelf.convert('L')
        dark, left = (band(gray, x + offset, y, 6)[0] for offset in (0, -24))
    with Image.open(folder / 'hotel_original_reload.jpg') as ash:
        y = np.arange(165, 226)
        edge = band(ash, np.rint(1257 - .9 * (y - 155)).astype(int), y, 5)
    return dict(shelfDark=dark, shelfLeft=left, ashEdgeRGB=edge)


def stock(dependencies):
    wanted = {dep['path']: dep for dep in dependencies}
    found = {}
    for folder in SCAN['FOLDERS']:
        for name, item in SCAN['directory'](SCAN['GAME'] / folder / 'pak01_dir.vpk'):
            if name not in wanted or name in found:
                continue
            chunk, pos, size, prefix, crc = item
            with chunk.open('rb') as f:
                f.seek(pos)
                data = prefix + f.read(size)
            dep = wanted[name]
            if (dep['source'] != folder + '/pak01_dir.vpk' or dep['crc'] != f'{crc:08x}' or
                    zlib.crc32(data) != crc or len(data) != len(prefix) + size):
                raise ValueError('Changed stock dependency ' + name)
            found[name] = data
    if found.keys() != wanted.keys():
        raise ValueError('Missing stock dependency')
    return found


def texture(data):
    for level, w, h, fmt, pixels in SCAN['levels'](data):
        if level == 0 and fmt in (13, 15):
            return Image.frombytes('RGBA', (w, h), bytes(pixels), 'bcn', 1 if fmt == 13 else 3)
    raise ValueError('Expected DXT1 or DXT5')


def audit():
    captures = []
    for pair in [('75a58323ef', 'bc6a88438e'), ('271ee0fe3d', '145564b505')]:
        captures.append([{**row, **capture(row['run'])} for row in COMPARE['compare'](pair)])
    # Reuse the reviewed mapping and runtime checks, including actual DDS bytes and draw flags.
    for mode, run in [('original', '271ee0fe3d'), ('reference', '145564b505')]:
        log = PERF / ('remix_batch-vis_' + run) / 'console.log'
        rows = json.loads(subprocess.check_output(['node', HERE / 'remix-props.cjs', '--replay', mode, log]))
    local = PERF / 'remix-reference-m2-xy/local'
    raw = stock(dep for row in rows for dep in row['dependencies'])
    normals = json.loads((PERF / 'remix-batch-m2-xy/source/normal-report.json').read_text())
    materials = []
    for row in rows:
        vmt, base, extra = [raw[d['path']] for d in row['dependencies']]
        phong = b'$basemapalphaphongmask' in vmt.lower()
        mask = texture(base).getchannel('A') if phong else texture(extra).convert('L')
        with Image.open(local / row['values']['orm']) as orm:
            roughness, metal = (round(float(np.asarray(orm.getchannel(c)).mean()) / 255, 4) for c in 'GB')
        normal = next(n for n in normals if n['sha256'] + '.dds' == row['values']['normal'])
        rms = normal['rmseDegreesByMip']
        if len(rms) != row['maps']['normal']['levels'] or not all(0 <= e <= 5 for e in rms):
            raise ValueError('Invalid normal conversion history')
        materials.append(dict(material=row['material'], vmt=' '.join(vmt.decode('latin1').split()),
                              mask='base alpha' if phong else 'envmapmask', size=mask.size,
                              maskMean=round(float(np.asarray(mask).mean()), 2), maskRange=mask.getextrema(),
                              maskLevels=len(mask.getcolors()), extraRGB=texture(extra).convert('RGB').getextrema(),
                              roughness=roughness, metallic=metal, normalMips=len(rms), maxRmsDegrees=max(rms)))
    return dict(capturePairs=captures, materials=materials)


if __name__ == '__main__':
    print(json.dumps(audit(), indent=2))
