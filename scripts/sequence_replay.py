"""Replay ordered DX9 inputs against both APIs and localize spatial and temporal errors."""
import argparse
import hashlib
import json
from pathlib import Path
import runpy
import struct
import sys

import numpy as np

from input_replay import BIN, ROOT, draw_fixture, packet, require, run_packet

validate = runpy.run_path(str(ROOT/'scripts/compare-render-captures.py'))['validate']


def read_frames(trace, expected):
    frames = {}
    images = {}
    last = (-1, -1)
    with trace.open('rb') as stream:
        for n, line in enumerate(stream, 1):
            require(n <= 4096 and len(line) <= 135 << 20 and line.endswith(b'\n'), 'invalid capture size')
            row = json.loads(line)
            validate(row, 'dx9')
            key = row['frame'], row['draw']
            require(key > last, f'unordered record {key}')
            last = key
            src = row.get('inputs', {})
            require('rgba' in src, f"{key} {row['material']}: {src.get('error', 'missing inputs')}")
            pixels = src['rgba']
            if isinstance(pixels, list):
                require(tuple(pixels) in images, f'missing texture reference at {key}')
                desc, pixels = images[tuple(pixels)]
                require(row['textures']['0'][1:] == desc[1:], 'texture dimensions mismatch')
                src['rgba'] = pixels
            else:
                images[key] = row['textures']['0'], pixels
            frames.setdefault(key[0], []).append(row)
    require(2 <= expected <= 120 and len(frames) == expected, 'wrong frame count')
    require(max(frames)-min(frames)+1 == expected, 'nonconsecutive frame IDs')
    return frames


def encode(row, vcs):
    src = row['inputs']
    require(src['cull'] in (1, 2, 3), 'invalid cull')
    # Only the two Unlit pairs checked in draw_fixture. Neither reads NORMAL or s15.
    require(row['samplerMask'] in (1, 32769), 'unexpected texture slots')
    require(int(row['format'], 16) in (0x80005, 0x80205, 0x80007, 0x80207), 'unexpected layout')
    normalized = dict(row, cull=0, samplerMask=1, srgbRead=row['srgbRead'] & 1, format='80005')
    ib = bytes.fromhex(src['ib'])
    vb = bytes.fromhex(src['vb'])
    require(len(ib) == row['indices']*2 and len(vb) == row['vertices']*24, 'invalid geometry')
    raw = dict(src, clearRGBA=[0]*4, clearDepth=1, clearStencil=0, size=row['viewport'][2:],
               vertices=list(struct.iter_unpack('<3f4B2f', vb)), indices=struct.unpack(f"<{len(ib)//2}H", ib),
               texture=row['textures']['0'])
    return packet(draw_fixture(normalized, raw, raw_registers=True), vcs)[16:]


def batches(frames, size, vcs):
    data, ends, count = bytearray(), [], 0
    for frame, rows in frames.items():
        block = bytearray()
        for i, row in enumerate(rows):
            require(row['viewport'] == [0, 0, *size], 'viewport changed')
            block += encode(row, vcs)
            block += struct.pack('<3I', i == 0, i == len(rows)-1, row['inputs']['cull'])
            require(len(block) <= 128 << 20 and i < 512, 'single frame too large, narrow material filter')
        if count and (len(data)+len(block) > 96 << 20 or count+len(rows) > 512):
            yield struct.pack('<4sIII', b'LIR3', *size, count)+data, ends
            data, ends, count = bytearray(), [], 0
        data += block
        count += len(rows)
        ends.append((frame, count-1))
    yield struct.pack('<4sIII', b'LIR3', *size, count)+data, ends


def metric(delta, tolerance):
    absolute = np.abs(delta)
    ys, xs = np.where(absolute.max(axis=2) > tolerance)
    box = [int(xs.min()), int(ys.min()), int(xs.max()), int(ys.max())] if xs.size else None
    return dict(peak=int(absolute.max()), pixels=int(xs.size), bounds=box)


def compare(outputs, size, tolerance):
    previous = None
    previous_error = None
    w, h = size
    for frame, folder, index in outputs:
        def read(api, kind):
            path = folder/api/f'{index}-{kind}.raw'
            require(path.stat().st_size == w*h*4, f'bad readback {path}')
            return np.fromfile(path, np.uint8).reshape(h, w, 4)
        dx9 = read('dx9', 'color')[:, :, [2, 1, 0, 3]]
        dx11 = read('dx11', 'color')
        error = dx11.astype(np.int16)-dx9
        spatial = metric(error, tolerance)
        temporal = metric(error-previous_error, tolerance) if previous_error is not None else None
        hashes = {k: hashlib.sha256(a.tobytes()).hexdigest() for k, a in
                  [('dx9', dx9), ('dx11', dx11), ('d24s8', read('dx11', 'depth'))]}
        yield dict(frame=frame, spatial=spatial, temporal=temporal, hashes=hashes,
                   visible=bool(dx9.any()), moved=previous is not None and previous != hashes['dx9'],
                   location=[folder.name, index])
        previous, previous_error = hashes['dx9'], error


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('trace', type=Path)
    cli.add_argument('--frames', type=int, required=True)
    cli.add_argument('--out', type=Path, required=True)
    cli.add_argument('--tolerance', type=int, default=0)
    cli.add_argument('--require-motion', action='store_true')
    cli.add_argument('--hardware', action='store_true')
    cli.add_argument('--vcs', type=Path, default=BIN/'game/hl2/shaders/fxc')
    cli.add_argument('--exe', type=Path, default=BIN/'render_tests.exe')
    args = cli.parse_args()
    require(0 <= args.tolerance <= 255, 'invalid tolerance')
    frames = read_frames(args.trace, args.frames)
    size = next(iter(frames.values()))[0]['viewport'][2:]
    args.out.mkdir(parents=True)
    outputs, packets = [], []
    for number, (data, ends) in enumerate(batches(frames, size, args.vcs)):
        folder = args.out.resolve()/str(number)
        folder.mkdir()
        (folder/'packet.bin').write_bytes(data)
        packets.append(hashlib.sha256(data).hexdigest())
        run_packet(folder, args.exe, args.hardware)
        outputs.extend((frame, folder, index) for frame, index in ends)
    results = list(compare(outputs, size, args.tolerance))
    for result in results:
        result['draws'] = [[r['draw'], r['material']] for r in frames[result['frame']]]
    failed = [r['frame'] for r in results if any(r[k] and r[k]['pixels'] for k in ('spatial', 'temporal'))]
    motion = sum(r['moved'] for r in results)
    ok = not failed and any(r['visible'] for r in results) and (not args.require_motion or motion > 0)
    hashes = {str(p): hashlib.sha256(p.read_bytes()).hexdigest() for p in
              (args.trace, args.exe, args.exe.parent/'shaders/dx11_sm5.bin')}
    report = dict(ok=ok, scope='isolated draws on cleared attachments', size=size, tolerance=args.tolerance,
                  frames=results, failed=failed, packetSHA256=packets, sources=hashes, transitions=motion,
                  driver='hardware' if args.hardware else 'warp')
    (args.out/'report.json').write_text(json.dumps(report, indent=2), encoding='utf8')
    print('frames', len(results), 'changed', motion, 'failed', failed, 'ok', ok)
    return 0 if ok else 2


if __name__ == '__main__':
    sys.exit(main())
