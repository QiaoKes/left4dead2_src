"""Build the offline courtyard anti-sharpening control. Never used by the game."""
import argparse
from hashlib import sha256
import io
import json
from pathlib import Path
import re
import runpy
import subprocess

import numpy as np
from PIL import Image

codec = runpy.run_path(str(Path(__file__).with_name('courtyard-dds.py')))
PERF = codec['PERF']
TOP = 2048
GAIN = .20


def linear(rgb):
    s = rgb.astype(np.float32) / 255
    return np.where(s <= .04045, s / 12.92, ((s + .055) / 1.055) ** 2.4)


def srgb(x):
    s = np.where(x <= .0031308, 12.92*x, 1.055*np.maximum(0, x)**(1/2.4) - .055)
    return np.rint(np.clip(s, 0, 1)*255).astype(np.uint8)


def upsample(src):
    # Texel centres on a repeating surface. The first and last samples touch.
    for axis in (0, 1):
        out = np.repeat(src, 2, axis=axis)
        for idx, shift in ((0, 1), (1, -1)):
            select = [slice(None)] * src.ndim
            select[axis] = slice(idx, None, 2)
            out[tuple(select)] = .75 * src + .25 * np.roll(src, shift, axis=axis)
        src = out
    return src


def soften(top, lower, gain=GAIN):
    if (top.dtype != np.uint8 or lower.dtype != np.uint8 or lower.ndim != 3 or lower.shape[2] != 3 or
            not 0 <= gain <= 1 or
            top.shape != (lower.shape[0]*2, lower.shape[1]*2, 3)):
        raise ValueError('Expected adjacent RGB8 mips and a unit gain')
    coarse = upsample(linear(lower))
    return srgb(coarse + gain * (linear(top) - coarse))


def decoded(data):
    with Image.open(io.BytesIO(data)) as im:
        return np.asarray(im.convert('RGB'))


def stats(rgb):
    y = rgb @ [.2126, .7152, .0722]
    return dict(mean=float(y.mean()), delta1=float(np.mean([np.abs(y - np.roll(y, 1, axis=i)).mean()
                                                          for i in (0, 1)])))


def make(sample, run, two_levels=False):
    for name in (sample, run):
        if not re.fullmatch('[a-z0-9][a-z0-9-]{0,48}', name):
            raise ValueError('Expected safe run names')
    src = PERF/'courtyard-dds'/sample
    report = json.loads((src/'encode.json').read_text())
    if report['stockMipMax'] != 512 or not re.fullmatch('[a-z0-9][a-z0-9-]{0,48}', report['source']):
        raise ValueError('Expected reviewed stock-mip input')
    entry = report['maps']['albedo']
    if entry['input'] != 'materials/concrete/concrete_floor_02.vtf':
        raise ValueError('Unexpected surface')
    raw = (PERF/'ai-floor-surface'/report['source']/'full/source'/entry['input']).read_bytes()
    dds = (src/'albedo.dds').read_bytes()
    if sha256(raw).hexdigest() != entry['inputSha256'] or sha256(dds).hexdigest() != entry['sha256']:
        raise ValueError('Stale VTF or BC7 source')
    if dds[:148] != codec['header'](TOP, 99, 12) or len(raw) != 80 + 4*(4*TOP**2-1)//3:
        raise ValueError('Expected complete 2K courtyard input')
    dest = PERF/'courtyard-soft'
    for folder in (PERF.parent, PERF, dest):
        folder.mkdir(exist_ok=True)
        if folder.resolve() != folder:
            raise ValueError('Linked output')
    if (PERF/'courtyard-packs'/run).exists():
        raise ValueError('Use a fresh output name')
    out = dest/run
    out.mkdir()

    def mip(n):
        begin = 80 + 4*(n*n-1)//3
        pixels = np.frombuffer(raw, np.uint8, count=4*n*n, offset=begin).reshape(n, n, 4)
        if np.any(pixels[:, :, 3] != 255):
            raise ValueError('Expected opaque BGRA8')
        return pixels[:, :, 2::-1]

    top, lower = mip(TOP), mip(TOP//2)
    gain = .06 if two_levels else GAIN
    if two_levels:
        # The authored and stock 512 images do not have identical grains.
        # Derive a coarse estimate from the same 1K image for this filter only.
        coarse = linear(lower).reshape(512, 2, 512, 2, 3).mean(axis=(1, 3))
        lower = soften(lower, srgb(coarse), .25)
    filtered = soften(top, lower, gain)
    payload = bytearray()
    for pixels in ([filtered, lower] if two_levels else [filtered]):
        blocks = codec['encode'](Image.fromarray(pixels).convert('RGBA'), 'albedo')
        if len(blocks) != pixels.shape[0]**2:
            raise ValueError('Unexpected BC7 level length')
        payload.extend(blocks)
    tail = dds[148+len(payload):]
    candidate = dds[:148] + payload + tail
    original, after = stats(decoded(dds)), stats(decoded(candidate))
    if abs(after['mean']/original['mean'] - 1) > .02 or not 0 < after['delta1'] < original['delta1']:
        raise ValueError('Unexpected luminance or detail response')
    (out/'albedo.dds').write_bytes(candidate)
    info = dict(sample=sample, source=entry['sha256'], gain=gain,
                lowerGain=.25 if two_levels else 1., levelsChanged=2 if two_levels else 1,
                tailSha256=sha256(tail).hexdigest(), sha256=sha256(candidate).hexdigest(),
                before=original, after=after)
    (out/'filter.json').write_text(json.dumps(info, indent=2)+'\n')
    print(json.dumps(info), flush=True)
    subprocess.run(['node', str(Path(__file__).with_name('courtyard-pack.cjs')), sample, run, '--soft'], check=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sample')
    parser.add_argument('run')
    parser.add_argument('--two-levels', action='store_true', help='Also filter the authored 1K mip')
    args = parser.parse_args()
    make(args.sample, args.run, args.two_levels)
