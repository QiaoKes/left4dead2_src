"""Compare a selected unskinned infected draw across consecutive captured frames."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import sys

import numpy as np

from infected_replay import extract
from input_replay import ROOT, BIN, require
from sequence_replay import metric, validate

FORMATS = {15: int.from_bytes(b'DXT5', 'little'), 12: 21, 16: 22}


def select(trace, material, occurrence, count):
    frames, cache = {}, {}
    last = (-1, -1)
    with trace.open('rb') as stream:
        for n, line in enumerate(stream, 1):
            require(n <= 4096 and line.endswith(b'\n'), 'incomplete capture')
            row = json.loads(line)
            validate(row, 'dx9')
            key = row['frame'], row['draw']
            require(key > last, 'invalid order')
            last = key
            src = row.get('inputs', {})
            for slot, image in src.get('images', {}).items():
                data = image['data']
                desc = (image['format'], image['mips'], *row['textures'][slot][1:])
                if isinstance(data, list):
                    ref, payload = cache[(*data, slot)]
                    require(ref == desc, 'mismatched texture reference')
                else:
                    payload = bytes.fromhex(data)
                    cache[(*key, slot)] = desc, payload
                image['data'] = payload
            frames.setdefault(key[0], [])
            if material == row['material']:
                frames[key[0]].append(row)
    require(2 <= count <= 120 and len(frames) == count and max(frames)-min(frames)+1 == count,
            'incomplete frame window')
    require(occurrence >= 0 and all(len(v) > occurrence for v in frames.values()), 'draw missing from frame')
    return [v[occurrence] for v in frames.values()]


def write_packet(rows, path):
    last = {}
    with path.open('xb') as out:
        out.write(struct.pack('<4sI', b'LIS1', len(rows)))
        for row in rows:
            src = row['inputs']
            require(src.get('kind') == 'infected', str(src.get('error', 'missing inputs')))
            require(row['vs'] in (['infected_vs30', 0, 0], ['infected_vs30', 16, 0]) and
                    row['ps'] == ['infected_ps30', 60, 0], 'unsupported pair')
            require(row['viewport'] == rows[0]['viewport'] and row['viewport'][:2] == [0, 0], 'viewport')
            expected = dict(target='@default', depth='@default', depthWrite=1, alphaFunc=0, writeMask=15,
                            bias=0, blend=[0]*6, scissor=[0]*5, stencil=[0]*8, primitive=2)
            for k, v in expected.items():
                require(row[k] == v, f'unsupported {k}={row[k]}')
            require(set(src['images']) == {'0', '4', '5', '7'}, 'missing texture')
            out.write(struct.pack('<10I', *row['viewport'][2:], row['vs'][1], row['vertices'], row['indices'],
                                  row['srgbWrite'], src['cull'], row['depthFunc'], 4, 4))
            for field, size in [('vc', 4096), ('pc', 3584)]:
                raw = bytes.fromhex(row[field])
                require(len(raw) == size, f'incomplete {field}')
                out.write(raw)
            out.write(struct.pack('<4I', *src['vbBool']))
            for field, size in [('vb', 32*row['vertices']), ('ib', 2*row['indices'])]:
                raw = bytes.fromhex(src[field])
                require(len(raw) == size, f'incomplete {field}')
                out.write(raw)
            for slot in ('0', '4', '5', '7'):
                image = src['images'][slot]
                _, w, h = row['textures'][slot]
                _, u, v, _, small, large, mip, aniso = row['samplers'][slot]
                data = image['data']
                info = (int(slot), w, h, image['mips'], FORMATS[image['format']],
                        (row['srgbRead'] >> int(slot)) & 1, u, v, small, large, mip, aniso)
                require(data and len(data) <= 64 << 20, 'texture size')
                if last.get(slot) == (info, data):
                    data = b''
                else:
                    last[slot] = info, data
                out.write(struct.pack('<13I', *info, len(data)))
                out.write(data)
            require(out.tell() <= 512 << 20, 'sequence too large')


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('trace', type=Path)
    p.add_argument('--material', required=True)
    p.add_argument('--occurrence', type=int, default=0)
    p.add_argument('--frames', type=int, required=True)
    p.add_argument('--hardware', action='store_true')
    p.add_argument('--out', type=Path, required=True)
    p.add_argument('--tolerance', type=int, default=0)
    args = p.parse_args()
    require(0 <= args.tolerance <= 255, 'invalid tolerance')
    rows = select(args.trace, args.material, args.occurrence, args.frames)
    folder = args.out.resolve()
    folder.mkdir(parents=True)
    packet = folder/'infected-sequence.bin'
    write_packet(rows, packet)
    hashes = extract(BIN/'game/hl2/shaders/fxc', folder)
    exe = BIN/'render_tests.exe'
    for path in (exe, BIN/'shaders/dx11_sm5.bin', args.trace, packet):
        hashes[str(path)] = hashlib.sha256(path.read_bytes()).hexdigest()
    env = dict(os.environ, L4D2_INFECTED_SEQUENCE=str(folder))
    env.pop('L4D2_INPUT_HARDWARE', None)
    if args.hardware:
        env['L4D2_INPUT_HARDWARE'] = '1'
    env['PATH'] = str(ROOT/'src/lib/win64/bin') + os.pathsep + env['PATH']
    subprocess.run([exe, '--gtest_also_run_disabled_tests',
                    '--gtest_filter=NativeInfectedSequence.DISABLED_CompareRetail'], env=env, check=True, timeout=120)
    previous, last, results = None, None, []
    w, h = rows[0]['viewport'][2:]
    for index, row in enumerate(rows):
        a, b = [np.fromfile(folder/f'{api}-{index}.bgra', np.uint8).reshape(h,w,4) for api in ('dx9','dx11')]
        diff = b.astype(np.int16)-a
        results.append(dict(frame=row['frame'], draw=row['draw'], visible=int(a.any(axis=2).sum()),
                            changed=last is not None and not np.array_equal(last, a),
                            spatial=metric(diff, args.tolerance),
                            temporal=metric(diff-previous, args.tolerance) if index else None))
        previous, last = diff, a
    ok = all(r['visible'] and not r['spatial']['pixels'] and not (r['temporal'] or {}).get('pixels')
             for r in results) and any(r['changed'] for r in results)
    report = dict(ok=ok, material=args.material, occurrence=args.occurrence, frames=results, hashes=hashes,
                  hardware=args.hardware, tolerance=args.tolerance, size=[w,h])
    (folder/'report.json').write_text(json.dumps(report, indent=2), encoding='utf8')
    print('ok', ok, 'frames', len(results), 'changes', sum(r['changed'] for r in results),
          'max', max(r['spatial']['peak'] for r in results))
    return 0 if ok else 2


if __name__ == '__main__':
    sys.exit(main())
