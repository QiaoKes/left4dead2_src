"""Measure screen-space changes between consecutive replay_material events."""
import argparse
from collections import deque
import hashlib
from itertools import groupby
import json
from pathlib import Path
import re
import struct

import numpy as np

from replay_material import read


def rgb(path):
    fmt, data = read(path)
    if fmt not in ('DXGI-28', 'DXGI-29', 'DXGI-87', 'DXGI-91'):
        raise ValueError(f'expected an 8-bit RGBA/BGRA attachment in {path}')
    return data[:, :, 2::-1] if fmt in ('DXGI-87', 'DXGI-91') else data[:, :, :3]


def shadow_codes(raw, size):
    # D16_UNORM and R16_UNORM share R16_TYPELESS storage in native_textures.
    # RenderDoc may label those same 16 bits as R16_FLOAT in the saved DDS.
    # Limit this interpretation to identified shadow resources.
    if len(raw) < 148 or raw[:4] != b'DDS ' or raw[84:88] != b'DX10':
        raise ValueError('expected DX10 DDS shadow header')
    h, w = struct.unpack_from('<II', raw, 12)
    fmt, dimension, flags, count = struct.unpack_from('<4I', raw, 128)
    if (fmt not in (53, 54, 55, 56) or dimension != 3 or count != 1 or flags & 4 or
            [w, h] != size or not w*h or len(raw) != 148+2*w*h):
        raise ValueError('expected one D16 shadow surface')
    return np.frombuffer(raw, '<u2', offset=148).reshape(h, w)


def load_inputs(folder, event):
    inputs = {}
    for slot, meta in event['inputs'].items():
        if not re.fullmatch(r'\d+', slot):
            raise ValueError('invalid sampler slot')
        path = folder/f'input-t{slot}.dds'
        raw = path.read_bytes()
        if hashlib.sha256(raw).hexdigest() != meta['sha256']:
            raise ValueError(f'input digest mismatch at {path}')
        name = meta['name'].lower()
        if name.startswith('_rt_shadowdepthtexture_'):
            inputs[slot, name] = shadow_codes(raw, meta['size'])
        elif name in ('_rt_fullframefb', '_rt_waterreflection', '_rt_waterrefraction'):
            image = rgb(path)
            if list(image.shape[1::-1]) != meta['size']:
                raise ValueError('input size mismatch')
            inputs[slot, name] = image
    return inputs


def capture(root, events):
    # Accumulate only the selected draws. The end of one event need not equal
    # the beginning of the next if other materials were drawn in between.
    response = mask = first_depth = None
    inputs = {}
    counts = []
    for event in events:
        folder = root/f"{event['frame']}-{event['event']}"
        before, after = (rgb(folder/f'{s}-color0.dds') for s in ('before', 'after'))
        (fmt, z0), (other, z1) = (read(folder/f'{s}-depth.dds') for s in ('before', 'after'))
        if (before.shape != after.shape or fmt != 'D24S8' or other != fmt or z0.shape != z1.shape
                or before.shape[:2] != z0.shape[:2]):
            raise ValueError(f'incompatible attachments in {folder}')
        if mask is None:
            mask = np.zeros(z0.shape[:2], dtype=bool)
            response = np.zeros(mask.shape, dtype=np.float32)
            first_depth = z0[:, :, 0]
        if mask.shape != z0.shape[:2]:
            raise ValueError('different render targets in one frame')
        delta = after.astype(np.int16)-before
        color = np.any(delta, axis=2)
        depth = z0[:, :, 0] != z1[:, :, 0]
        stencil = z0[:, :, 1] != z1[:, :, 1]
        observed = dict(rgb=int(color.sum()), depth=int(depth.sum()), stencil=int(stencil.sum()))
        if observed != event['changed']:
            raise ValueError(f'attachment counts disagree with report in {folder}')
        counts.append(dict(draw=event['draw'], event=event['event'], **observed))
        mask |= color | depth
        response += delta @ np.array([.2126, .7152, .0722], dtype=np.float32)
        for key, data in load_inputs(folder, event).items():
            if key in inputs and not np.array_equal(inputs[key], data):
                raise ValueError(f'input changed within frame at {key}')
            inputs[key] = data
    shader = events[0]['ps'][0]
    names = [name for _, name in inputs]
    if shader.startswith('flashlight') and not any(n.startswith('_rt_shadowdepthtexture_') for n in names):
        raise ValueError('missing shadow depth input')
    if shader.startswith('water') and ('_rt_waterreflection' not in names or
            not {'_rt_fullframefb', '_rt_waterrefraction'}.intersection(names)):
        raise ValueError('missing water reflection or refraction input')
    return dict(frame=events[0]['frame'], draws=counts, mask=mask, response=response,
                z0=first_depth, z1=z1[:, :, 0], inputs=inputs)


def describe(sample):
    visible = sample['mask']
    value = sample['response'][visible]
    return dict(frame=sample['frame'], draws=sample['draws'], activePixels=int(visible.sum()),
                brighter=int((value > 0).sum()), darker=int((value < 0).sum()),
                meanLumaDelta=float(value.mean()) if value.size else None,
                shadowRanges={str(slot): [int(image.min()), int(image.max())]
                              for (slot, _), image in sample['inputs'].items() if image.ndim == 2})


def transition(a, b):
    if a['mask'].shape != b['mask'].shape or a['inputs'].keys() != b['inputs'].keys():
        raise ValueError('sequence dimensions or selected inputs changed')
    lost = a['mask'] & ~b['mask']
    gained = b['mask'] & ~a['mask']
    common = a['mask'] & b['mask']
    inputs = {}
    for key, earlier in a['inputs'].items():
        later = b['inputs'][key]
        if earlier.shape != later.shape:
            raise ValueError('input dimensions changed')
        error = np.abs(later.astype(np.int32)-earlier)
        peak = error.max(axis=2) if error.ndim == 3 else error
        inputs[str(key[0])] = dict(name=key[1], changed=int(np.count_nonzero(peak)),
                                   maxAbs=int(peak.max()), meanAbs=float(error.mean()))
    drift = np.abs(b['response']-a['response'])[common]
    return dict(frame=b['frame'], gained=int(gained.sum()), lost=int(lost.sum()),
                shared=int(common.sum()), inputs=inputs,
                lostWithCloserDepth=int((lost & (b['z0'] < a['z1'])).sum()),
                gainedBehindPreviousDepth=int((gained & (a['z0'] < b['z1'])).sum()),
                meanLumaDrift=float(drift.mean()) if drift.size else None,
                p99LumaDrift=float(np.quantile(drift, .99)) if drift.size else None)


def pulse(a, b, c, threshold):
    # A transient must reverse direction and return near the original value.
    # Screen-space evidence: moving objects, a light or ripples can all do this.
    stable = (a['z0'] == b['z0']) & (b['z0'] == c['z0'])
    common = a['mask'] & b['mask'] & c['mask']
    shared = stable & common
    x, y, z = (s['response'] for s in (a, b, c))
    jump = np.minimum(abs(y-x), abs(z-y))
    screen = common & (jump >= threshold) & (abs(z-x) <= 1)
    candidates = stable & screen
    location = None
    if candidates.any():
        v, u = np.unravel_index(np.where(candidates, jump, 0).argmax(), jump.shape)
        location = [int(u), int(v)]
    return dict(frame=b['frame'], shared=int(common.sum()), screenPulses=int(screen.sum()),
                stableShared=int(shared.sum()), pulsePixels=int(candidates.sum()),
                peakXY=location, droppedPixels=int((stable & a['mask'] & ~b['mask'] & c['mask']).sum()))


def projections(trace, report):
    """Accept world-space passes with a single camera per frame."""
    expected = {(e['frame'], e['draw']): e['ps'] for e in report['events']}
    matrices = {}
    with trace.open(encoding='utf8') as stream:
        for line in stream:
            row = json.loads(line)
            key = row['frame'], row['draw']
            if key not in expected or row['ps'] != expected[key] or row['material'] != report['material']:
                continue
            if row['api'] != 'dx11' or row['viewport'][:2] != [0, 0]:
                raise ValueError('expected full-target DX11 capture')
            registers = np.frombuffer(bytes.fromhex(row['vc']), '<f4').reshape(-1, 4)
            matrix = registers[4:8].astype(float)
            if (matrix.shape != (4, 4) or not np.isfinite(matrix).all() or
                    not np.array_equal(matrix, registers[8:12]) or np.linalg.matrix_rank(matrix) != 4):
                raise ValueError('expected invertible matching world projection registers')
            frame = row['frame']
            size = row['viewport'][2:]
            old, prior_size = matrices.setdefault(frame, (matrix, size))
            if not np.array_equal(old, matrix) or size != prior_size:
                raise ValueError('multiple views in one frame')
            del expected[key]
    if expected:
        raise ValueError('missing projection for a selected event')
    return matrices


def reproject(center, other, x, y):
    """Project world positions reconstructed from the center draw's D24 codes."""
    h, w = center['mask'].shape
    # SetPosition adds a half-pixel offset. Source pixel centers are integers.
    clip = np.array([2*x/w-1, 1-2*y/h, center['z1'][y, x]/0xffffff, np.ones(len(x))])
    q = (other['projection'] @ np.linalg.inv(center['projection'])) @ clip
    visible = (q[3] > 0) & (q[2] >= 0) & (q[2] <= q[3])
    q[:3] /= np.where(visible, q[3], 1)
    u, v = (q[0]+1)*w/2, (1-q[1])*h/2
    visible &= (u >= 0) & (u < w-1) & (v >= 0) & (v < h-1)
    u, v = np.where(visible, u, 0), np.where(visible, v, 0)
    i, j = u.astype(int), v.astype(int)
    value = np.zeros(len(x))
    low, high = np.full(len(x), 0xffffff), np.zeros(len(x))
    support = visible.copy()
    for dx, wx in enumerate((1-(u-i), u-i)):
        for dy, wy in enumerate((1-(v-j), v-j)):
            xy = j+dy, i+dx
            support &= other['mask'][xy]
            depth = other['z1'][xy]
            low = np.minimum(low, depth)
            high = np.maximum(high, depth)
            value += wx*wy*other['response'][xy]
    # A full bilinear footprint and depth within the neighbors' envelope
    # reject edges and disocclusions. Retain counts for excluded samples.
    z = q[2]*0xffffff
    behind = visible & (z > high+4)
    matched = support & (z >= low-4) & ~behind
    return value, matched, dict(inBounds=int(visible.sum()), behind=int(behind.sum()),
                                fullFootprint=int(support.sum()), matched=int(matched.sum()))


def aligned_pulse(a, b, c, threshold):
    y, x = np.nonzero(b['mask'])
    before, left, prior = reproject(b, a, x, y)
    after, right, following = reproject(b, c, x, y)
    shared = left & right
    current = b['response'][y, x]
    jump = np.minimum(abs(before-current), abs(after-current))
    candidates = shared & (jump >= threshold) & (abs(after-before) <= 1)
    index = np.where(candidates, jump, 0).argmax() if candidates.any() else None
    return dict(previous=prior, following=following, shared=int(shared.sum()),
                pulsePixels=int(candidates.sum()),
                peakXY=[int(x[index]), int(y[index])] if index is not None else None,
                peakLumaDeltas=[float(s[index]) for s in (before, current, after)]
                               if index is not None else None)


def analyze(root, threshold=8, trace=None):
    report = json.loads((root/'report.json').read_text('utf8'))
    if not 1 < threshold <= 255:
        raise ValueError('pulse threshold must exceed the one-code return tolerance')
    frames, transitions, pulses = [], [], []
    views = projections(trace, report) if trace else {}
    history = deque(maxlen=2)
    for frame, group in groupby(report['events'], key=lambda e: e['frame']):
        events = list(group)
        if (type(frame) is not int or frame < 0 or (history and frame != history[-1]['frame']+1)
                or any(type(e['event']) is not int or e['event'] <= 0 or e['ps'][0] != report['shader']
                       for e in events)
                or any(a['event'] >= b['event'] for a, b in zip(events, events[1:]))):
            raise ValueError('invalid event order or shader')
        sample = capture(root, events)
        if trace:
            sample['projection'], size = views[frame]
            if list(sample['mask'].shape[::-1]) != size:
                raise ValueError('viewport and attachment sizes disagree')
        frames.append(describe(sample))
        if history:
            transitions.append(transition(history[-1], sample))
        if len(history) == 2:
            pulses.append(pulse(*history, sample, threshold))
            if trace:
                pulses[-1]['reprojected'] = aligned_pulse(*history, sample, threshold)
        history.append(sample)
    if len(frames) < 2:
        raise ValueError('expected consecutive frames')
    return dict(material=report['material'], shader=report['shader'], pulseThreshold=threshold,
                traceSHA256=hashlib.sha256(trace.read_bytes()).hexdigest() if trace else None,
                scope='DX11 screen-space RGB/depth changes, 8-bit luma deltas and raw depth codes. '
                      'Depth order assumes smaller is closer. Motion and shading are not separated. '
                      'Pulses and coverage changes are review candidates only.',
                frames=frames, transitions=transitions, pulses=pulses)


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('events', type=Path)
    cli.add_argument('--out', type=Path, required=True)
    cli.add_argument('--pulse-threshold', type=int, default=8)
    cli.add_argument('--trace', type=Path, help='DX11 JSONL for world-space camera reprojection')
    args = cli.parse_args()
    result = analyze(args.events, args.pulse_threshold, args.trace)
    with args.out.open('x', encoding='utf8') as stream:
        json.dump(result, stream, indent=2, allow_nan=False)
    print('frames', len(result['frames']), 'active', [f['activePixels'] for f in result['frames']],
          'screen pulses', [p['screenPulses'] for p in result['pulses']],
          'stable-depth pulses', [p['pulsePixels'] for p in result['pulses']])
    if args.trace:
        print('reprojected pulses', [p['reprojected']['pulsePixels'] for p in result['pulses']])
