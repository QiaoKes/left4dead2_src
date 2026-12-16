"""Replay selected DX11 material events with their original preceding GPU commands."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import runpy
import subprocess

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
read = runpy.run_path(str(ROOT/'scripts/render-diff.py'))['read']


def coverage(folder, event, count):
    """Classify only whole-draw exclusions supported by the replay counters."""
    fields, vertices = {}, []
    for line in (folder/'coverage.tsv').read_text('ascii').splitlines():
        key, *values = line.split('\t')
        if key == 'clip':
            vertices.append(list(map(float, values[1:])))
        elif key == 'viewport':
            fields[key] = list(map(float, values))
        else:
            fields[key] = int(values[0])
    clip = np.array(vertices)
    if (fields['event'] != event or not count or clip.shape != (count, 4)
            or not np.isfinite(clip).all() or
            any(not 0 <= fields[k] < 2**64-1 for k in ('rasterized', 'ps', 'passed'))):
        raise ValueError('invalid post-VS replay or counter data')
    fields['result'] = 'samples_passed' if fields['passed'] else 'unresolved'
    if (clip[:, 3] <= 0).any():
        return fields
    ndc = clip[:, :3]/clip[:, 3:]
    low, high = ndc.min(axis=0), ndc.max(axis=0)
    fields['ndcBounds'] = [low.tolist(), high.tolist()]
    if fields['passed'] or fields['ps']:
        return fields
    eps = 1e-6
    if not fields['rasterized']:
        if (low[:2] > 1+eps).any() or (high[:2] < -1-eps).any():
            fields['result'] = 'outside_xy'
        elif fields['depthClip'] and (low[2] > 1+eps or high[2] < -eps):
            fields['result'] = 'outside_depth'
    elif fields['depthTest'] and low[2] >= 0 and high[2] <= 1:
        fmt, depth = read(folder/'before-depth.dds')
        h, w = depth.shape[:2]
        if fmt != 'D24S8' or fields['viewport'] != [0, 0, w, h]:
            return fields
        # All triangles at positive w lie inside their projected vertex bounds.
        # An earlier surface nearer everywhere in that box excludes every sample.
        xy = np.clip((ndc[:, :2]*[1, -1]+1)*[w/2, h/2], [0, 0], [w, h])
        x, y = np.floor(xy.min(axis=0)).astype(int).tolist()
        right, bottom = np.ceil(xy.max(axis=0)).astype(int).tolist()
        if x < right and y < bottom:
            farthest = float(depth[y:bottom, x:right, 0].max())/0xffffff
            fields.update(screenBounds=[x, y, right, bottom], maxPriorDepth=farthest)
            if low[2] > farthest + eps:
                fields['result'] = 'behind_depth'
    return fields


def window(frames, bounds):
    if bounds is None:
        return frames
    first, last = bounds
    subset = [f for f in frames if first <= f['frame'] <= last]
    if first >= last or len(subset) != last-first+1:
        raise ValueError('expected a complete multi-frame range')
    return subset


def select(trace, frames, material, shader, *, subset=False):
    if len(frames) < 2 or any(b['frame'] != a['frame']+1 for a,b in zip(frames, frames[1:])):
        raise ValueError('expected consecutive captures')
    selected = {f['frame']: [] for f in frames}
    for row in trace:
        if row['version'] != 1 or row['api'] != 'dx11':
            raise ValueError('expected DX11 version 1')
        if subset and row['frame'] not in selected:
            continue
        if row['material'] == material and row['ps'][0] == shader:
            if row['frame'] not in selected:
                raise ValueError('unexpected frame in trace')
            selected[row['frame']].append(row)
    if not all(selected.values()):
        raise ValueError('missing requested pass in sequence')
    return selected


def measure(folder, row, slots):
    result = {}
    for name in ('color0', 'depth'):
        fmt, before = read(folder/f'before-{name}.dds')
        other, after = read(folder/f'after-{name}.dds')
        if fmt != other or before.shape != after.shape:
            raise ValueError('inconsistent attachment layout')
        if name == 'depth' and fmt != 'D24S8':
            raise ValueError('expected D24S8')
        if name == 'depth':
            result['depth'], result['stencil'] = (before != after).sum(axis=(0,1)).tolist()
        else:
            result['rgb'] = int((before[:,:,:3] != after[:,:,:3]).any(axis=2).sum())
    inputs = {}
    for slot in slots:
        tex, w, h = row['textures'][str(slot)]
        path = folder/f'input-t{slot}.dds'
        raw = path.read_bytes()
        offset = 148 if raw[84:88] == b'DX10' else 128
        if (raw[:4] != b'DDS ' or len(raw) <= offset or int.from_bytes(raw[12:16], 'little') != h
                or int.from_bytes(raw[16:20], 'little') != w):
            raise ValueError(f'invalid t{slot} dimensions for {tex}')
        inputs[slot] = dict(name=tex, size=[w,h], sha256=hashlib.sha256(raw).hexdigest(),
                            payloadSHA256=hashlib.sha256(raw[offset:]).hexdigest())
    return dict(changed=result, inputs=inputs)


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('capture', type=Path)
    cli.add_argument('replay', type=Path)
    cli.add_argument('--material', required=True)
    cli.add_argument('--shader', required=True)
    cli.add_argument('--slots', nargs='+', type=int, required=True)
    cli.add_argument('--out', type=Path, required=True)
    cli.add_argument('--coverage', action='store_true', help='inspect post-VS geometry and GPU counters')
    cli.add_argument('--frames', nargs=2, type=int, metavar=('FIRST', 'LAST'))
    args = cli.parse_args()
    frames = window(json.loads((args.replay/'frames.json').read_text('utf8')), args.frames)
    with (args.capture/'render-dx11.jsonl').open(encoding='utf8') as file:
        selected = select(map(json.loads, file), frames, args.material, args.shader, subset=args.frames is not None)
    args.out.mkdir(parents=True)
    results = []
    for frame in frames:
        src = args.capture/frame['source']
        if hashlib.sha256(src.read_bytes()).hexdigest() != frame['sha256'].lower():
            raise ValueError('capture hash mismatch')
        markers = (args.replay/frame['directory']/'draws.tsv').read_text('utf8')
        for row in selected[frame['frame']]:
            tag = "L4D2 f={frame} d={draw} p={pass}".format_map(row)
            event, = re.findall(r'^(\d+)\tmarker\t'+re.escape(tag)+'$', markers, re.M)
            folder = args.out/f"{row['frame']}-{event}"
            options = ['--coverage'] if args.coverage else []
            subprocess.run([ROOT/'build/tools/render-replay/replay.exe', src, folder, event, *options],
                           check=True, timeout=120)
            results.append(dict(frame=row['frame'], draw=row['draw'], event=int(event), ps=row['ps'],
                                **measure(folder, row, args.slots)))
            if args.coverage:
                results[-1]['coverage'] = coverage(folder, int(event), row['indices'])
    visible = sorted({r['frame'] for r in results if r['changed']['rgb']})
    report = dict(material=args.material, shader=args.shader, events=results, visibleFrames=visible,
                  unchangedFrames=sorted(set(selected)-set(visible)))
    (args.out/'report.json').write_text(json.dumps(report, indent=2), 'utf8')
    if not report['visibleFrames']:
        raise SystemExit(2)


if __name__ == '__main__':
    main()
