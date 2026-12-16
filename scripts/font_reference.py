"""Compare replayed menu glyphs with independent point-sampled sRGB compositing."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import sys

import numpy as np

from sequence_replay import read_frames, require


def linear(x):
    return np.where(x <= .04045, x/12.92, ((x+.055)/1.055)**2.4)


def srgb(x):
    return np.where(x <= .0031308, x*12.92, 1.055*x**(1/2.4)-.055)


def validate_state(row, width, height):
    expected = dict(material='__fontpage', passes=1, primitive=2, base=0, format='80007',
                    vs=['vertexlit_and_unlit_generic_vs30', 16, 0],
                    ps=['vertexlit_and_unlit_generic_ps30', 256, 0],
                    viewport=[0, 0, width, height], target='@default', depth='@default',
                    depthFunc=0, bias=0, depthWrite=0, alphaFunc=0, writeMask=7, cull=1,
                    srgbWrite=1, samplerMask=32769, srgbRead=32769, blend=[5, 6, 1, 5, 6, 1],
                    scissor=[0]*5, stencil=[1, 7, 1, 1, 3, 254, 255, 255])
    for key, value in expected.items():
        require(row[key] == value, 'unsupported font state ' + key)
    src = row['inputs']
    require(row['pass'] == 0 and src['mips'] == 1 and src['cull'] == 3 and
            row['samplers']['0'] == [0, 3, 3, 1, 1, 1, 0, 1], 'unsupported font sampler or geometry')
    vc, pc = [np.frombuffer(bytes.fromhex(row[k]), '<f4').reshape(-1, 4) for k in ('vc', 'pc')]
    projection = [[2/width, 0, 0, -1-1/width], [0, -2/height, 0, 1+1/height],
                  [0, 0, -.5, .5], [0, 0, 0, 1]]
    require(np.allclose(vc[4:8], projection, rtol=0, atol=2e-7) and
            np.allclose(vc[8:12], projection, rtol=0, atol=2e-7) and
            np.array_equal(vc[48:50], np.eye(2, 4)) and np.array_equal(vc[58:61], np.eye(3, 4)),
            'unsupported font transform')
    require(vc[16, 2] == 0 and np.all(pc[1] == 1) and pc[12, 2] == 0 and
            pc[12, 3] == pc[20, 3] == pc[30, 0] == 1, 'unsupported font modulation')


def composite(image, texture, quad, probe=None):
    # Pixel-aligned rectangles, uniform BGRA vertex color, UVs in atlas bounds.
    a, b, c, d = quad
    x, y, z, blue, green, red, alpha, u, v = a
    right, bottom, eu, ev = c[0], c[1], c[7], c[8]
    h, w = image.shape[:2]
    require(all(float(n).is_integer() for n in (x, y, right, bottom)) and
            0 <= x < right <= w and 0 <= y < bottom <= h and -1 <= z <= 1 and
            0 <= u < eu <= 1 and 0 <= v < ev <= 1 and c[2:7] == a[2:7] and
            b == (right, y, *a[2:7], eu, v) and d == (x, bottom, *a[2:7], u, ev),
            'unsupported font quad')
    x, y, right, bottom = map(int, (x, y, right, bottom))
    th, tw = texture.shape[:2]
    tx = np.floor((u+(np.arange(right-x)+.5)*(eu-u)/(right-x))*tw).astype(int)
    ty = np.floor((v+(np.arange(bottom-y)+.5)*(ev-v)/(bottom-y))*th).astype(int)
    pixels = texture[ty[:, None], tx] / 255.
    color = linear(pixels[:, :, :3]) * (np.array([red, green, blue])/255.)**2.2
    opacity = pixels[:, :, 3:] * (alpha/255.)
    dst = image[y:bottom, x:right]
    encoded = 255*srgb(linear(dst/255.)*(1-opacity) + color*opacity)
    dst[:] = np.rint(encoded)
    if probe is not None and x <= probe[0] < right and y <= probe[1] < bottom:
        i, j = probe[1]-y, probe[0]-x
        return dict(texelXY=[int(tx[j]), int(ty[i])], texelRGBA=texture[ty[i], tx[j]].tolist(),
                    vertexRGBA=[red, green, blue, alpha], encodedRGB=encoded[i, j].tolist(),
                    quantizedRGB=dst[i, j].tolist())


def render(rows, width, height, *, probe=None):
    image = np.zeros((height, width, 3), np.uint8)
    for row in rows:
        validate_state(row, width, height)
        name, tw, th = row['textures']['0']
        require(re.fullmatch(r'__font_page_[0-9]+', name) and 0 < tw <= 4096 and 0 < th <= 4096,
                'unexpected font texture')
        src = row['inputs']
        texture = np.frombuffer(bytes.fromhex(src['rgba']), np.uint8).reshape(th, tw, 4)
        vertices = list(struct.iter_unpack('<3f4B2f', bytes.fromhex(src['vb'])))
        indices = np.frombuffer(bytes.fromhex(src['ib']), '<u2')
        expected = np.arange(len(vertices)//4)[:, None]*4 + [0, 1, 2, 0, 2, 3]
        require(len(vertices) == row['vertices'] > 0 and len(vertices) % 4 == 0 and
                len(indices) == row['indices'] and np.array_equal(indices, expected.ravel()),
                'unsupported font geometry')
        for i in range(0, len(vertices), 4):
            sample = composite(image, texture, vertices[i:i+4], probe['xy'] if probe else None)
            if sample is not None:
                probe['layers'].append(dict(draw=row['draw'], quad=i//4, atlas=name, **sample))
    return image


def errors(dx9, dx11, reference):
    raw = np.abs(dx11.astype(np.int16) - dx9)
    large = raw.max(axis=2) > 1

    def stats(delta):
        return dict(peak=int(delta.max()), total=int(delta.sum()), disputed=int(delta[large].sum()))

    ref = reference.astype(np.int16)
    a, b = [stats(np.abs(img-ref)) for img in (dx9, dx11)]
    return dict(raw=stats(raw), dx9=a, dx11=b, withinOne=b['peak'] <= 1,
                noWorse=all(b[k] <= a[k] for k in a))


def peak_probe(rows, dx9, dx11, reference):
    # The reference rounds after every glyph. Show each layer, including
    # transparent samples, without inferring intermediate GPU values.
    error = np.abs(dx11.astype(np.int16) - reference)
    y, x, _ = np.unravel_index(error.argmax(), error.shape)
    probe = dict(xy=[int(x), int(y)], dx9=dx9[y, x].tolist(), dx11=dx11[y, x].tolist(),
                 reference=reference[y, x].tolist(), layers=[])
    render(rows, *reference.shape[1::-1], probe=probe)
    return probe


def evaluate(trace, directory):
    report = json.loads((directory/'report.json').read_text('utf8'))
    digest = hashlib.sha256(trace.read_bytes()).hexdigest()
    require([value for path, value in report['sources'].items() if Path(path).resolve() == trace.resolve()]
            == [digest], 'trace SHA256 mismatch')
    require(report['scope'] == 'isolated draws on cleared attachments', 'unsupported replay scope')
    width, height = report['size']
    require(0 < width <= 4096 and 0 < height <= 4096, 'invalid size')
    frames = read_frames(trace, len(report['frames']))
    results = []
    previous = (-1, -1)
    for (frame, rows), record in zip(frames.items(), report['frames'], strict=True):
        require(frame == record['frame'] and record['draws'] == [[r['draw'], r['material']] for r in rows],
                'frame or draw mismatch')
        folder, index = record['location']
        require(re.fullmatch(r'0|[1-9][0-9]*', folder) and type(index) is int and index >= 0 and
                (int(folder), index) > previous, 'invalid readback location')
        previous = int(folder), index
        reference = render(rows, width, height)
        colors = []
        for api in ('dx9', 'dx11'):
            path = directory/folder/api/f'{index}-color.raw'
            require(path.stat().st_size == width*height*4, 'readback size mismatch')
            rgba = np.fromfile(path, np.uint8).reshape(height, width, 4)
            if api == 'dx9':
                rgba = rgba[:, :, [2, 1, 0, 3]]
            require(hashlib.sha256(rgba.tobytes()).hexdigest() == record['hashes'][api],
                    'readback SHA256 mismatch')
            require(not rgba[:, :, 3].any(), 'unexpected alpha write')
            colors.append(rgba[:, :, :3])
        result = dict(frame=frame, **errors(*colors, reference))
        if not (result['withinOne'] and result['noWorse']):
            result['peakProbe'] = peak_probe(rows, *colors, reference)
            result['worseMetrics'] = [k for k in result['dx11'] if result['dx11'][k] > result['dx9'][k]]
        results.append(result)
    summary = {k: dict(peak=max(r[k]['peak'] for r in results), total=sum(r[k]['total'] for r in results),
                       disputed=sum(r[k]['disputed'] for r in results)) for k in ('raw', 'dx9', 'dx11')}
    require(any(r['visible'] for r in report['frames']), 'empty sequence')
    failed = [r['frame'] for r in results if not (r['withinOne'] and r['noWorse'])]
    return dict(traceSHA256=digest, scope='RGB8 font quads only', summary=summary, frames=results,
                failed=failed, ok=not failed)


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('trace', type=Path)
    cli.add_argument('replay', type=Path)
    cli.add_argument('--out', type=Path, required=True)
    args = cli.parse_args()
    result = evaluate(args.trace, args.replay)
    with args.out.open('x', encoding='utf8') as stream:
        json.dump(result, stream, indent=2)
    print('frames', len(result['frames']), result['summary'], 'failed', result['failed'])
    return 0 if result['ok'] else 2


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (OSError, ValueError, KeyError, IndexError, TypeError, struct.error) as exc:
        sys.exit(str(exc))
