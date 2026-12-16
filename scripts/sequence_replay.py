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


def readback(folder, index, size, api, kind='color'):
    w, h = size
    path = folder/api/f'{index}-{kind}.raw'
    require(path.stat().st_size == w*h*4, f'bad readback {path}')
    data = np.fromfile(path, np.uint8).reshape(h, w, 4)
    return data[:, :, [2, 1, 0, 3]] if api == 'dx9' else data


def first_draw_error(outputs, frames, size, tolerance):
    # Search every prefix in submission order. Error need not be monotonic:
    # a later opaque pass may overwrite an earlier mismatch.
    for frame, folder, end in outputs:
        rows = frames[frame]
        for index, row in enumerate(rows, end+1-len(rows)):
            a = readback(folder, index, size, 'dx9')
            b = readback(folder, index, size, 'dx11')
            delta = b.astype(np.int16)-a
            if np.abs(delta).max() > tolerance:
                return dict(frame=frame, draw=row['draw'], material=row['material'],
                            location=[folder.name, index], spatial=metric(delta, tolerance))
    return None


def compare(outputs, size, tolerance):
    previous = None
    previous_error = None
    for frame, folder, index in outputs:
        dx9 = readback(folder, index, size, 'dx9')
        dx11 = readback(folder, index, size, 'dx11')
        error = dx11.astype(np.int16)-dx9
        spatial = metric(error, tolerance)
        temporal = metric(error-previous_error, tolerance) if previous_error is not None else None
        hashes = {k: hashlib.sha256(a.tobytes()).hexdigest() for k, a in
                  [('dx9', dx9), ('dx11', dx11), ('d24s8', readback(folder, index, size, 'dx11', 'depth'))]}
        yield dict(frame=frame, spatial=spatial, temporal=temporal, hashes=hashes,
                   visible=bool(dx9.any()), moved=previous is not None and previous != hashes['dx9'],
                   location=[folder.name, index])
        previous, previous_error = hashes['dx9'], error


def render_report(out, report):
    tools = runpy.run_path(str(ROOT/'scripts/render-diff.py'))
    rows = [('帧', '绘制次数', '空间峰值', '超差像素', '帧间峰值', '帧间超差像素')]
    panels = []
    first = report['firstDrawError']
    if first:
        folder, index = first['location']
        a, b = [readback(out/folder, index, report['size'], api) for api in ('dx9', 'dx11')]
        label = f"首次颜色超差 · 帧 {first['frame']} / 绘制 {first['draw']} · {first['material']}"
        panels.append((label, tools['panel'](a, b, 'RGBA', np.abs(b.astype(float)-a).max(axis=2))))
    for frame in report['frames']:
        spatial, temporal = frame['spatial'], frame['temporal'] or {}
        rows.append((frame['frame'], len(frame['draws']), spatial['peak'], spatial['pixels'],
                     temporal.get('peak', '—'), temporal.get('pixels', '—')))
    state = '通过' if report['ok'] else '未通过'
    summary = (f"{state} · DX9 HAL / DX11 {report['driver']} · {len(rows)-1} 帧 · "
               f"容差 {report['tolerance']} · 仅对比选中绘制的颜色，逐帧清空附件。")
    tools['html_report'](out/'report.html', '连续帧绘制对照', summary, rows, panels)


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('trace', type=Path)
    cli.add_argument('--frames', type=int, required=True)
    cli.add_argument('--out', type=Path, required=True)
    cli.add_argument('--tolerance', type=int, default=0)
    cli.add_argument('--require-motion', action='store_true')
    cli.add_argument('--hardware', action='store_true')
    cli.add_argument('--per-draw', action='store_true', help='read back every draw and locate the first color mismatch')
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
        run_packet(folder, args.exe, args.hardware, per_draw=args.per_draw)
        outputs.extend((frame, folder, index) for frame, index in ends)
    results = list(compare(outputs, size, args.tolerance))
    first = first_draw_error(outputs, frames, size, args.tolerance) if args.per_draw else None
    for result in results:
        result['draws'] = [[r['draw'], r['material']] for r in frames[result['frame']]]
    failed = [r['frame'] for r in results if any(r[k] and r[k]['pixels'] for k in ('spatial', 'temporal'))]
    motion = sum(r['moved'] for r in results)
    ok = not failed and not first and any(r['visible'] for r in results) and (not args.require_motion or motion > 0)
    hashes = {str(p): hashlib.sha256(p.read_bytes()).hexdigest() for p in
              (args.trace, args.exe, args.exe.parent/'shaders/dx11_sm5.bin')}
    report = dict(ok=ok, scope='isolated draws on cleared attachments', size=size, tolerance=args.tolerance,
                  frames=results, failed=failed, packetSHA256=packets, sources=hashes, transitions=motion,
                  driver='hardware' if args.hardware else 'warp', perDraw=args.per_draw, firstDrawError=first)
    (args.out/'report.json').write_text(json.dumps(report, indent=2), encoding='utf8')
    if args.per_draw:
        render_report(args.out, report)
    print('frames', len(results), 'changed', motion, 'failed', failed, 'ok', ok)
    return 0 if ok else 2


if __name__ == '__main__':
    sys.exit(main())
