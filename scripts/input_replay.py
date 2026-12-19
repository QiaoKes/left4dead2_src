"""Re-render local stock DX9 VCS and current native DX11 bytecode without starting a client."""
import argparse
import functools
import hashlib
import json
import math
import os
from pathlib import Path
import re
import runpy
import struct
import subprocess
import sys

from shader_audit import STD, dimensions
from shader_vcs import decode_vcs

ROOT = Path(__file__).resolve().parents[1]
BIN = ROOT/'build/profiles/tests/windows/x64/release'


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


@functools.lru_cache(maxsize=8)
def program(vcs, stage, name, fixed, dynamic):
    require(re.fullmatch(r'\w+_'+stage+'30', name), 'expected PC SM3 program')
    source = (vcs/(name+'.vcs')).read_bytes()
    records = {}
    _, aliases, header = decode_vcs(source, dimensions(STD/'fxctmp9'/(name+'.inc')), records)
    require(header['same_layout_size'], 'unverified VCS layout')
    code = records[aliases.get(fixed, fixed)][dynamic]
    require(len(code) % 4 == 0 and code[-4:] == b'\xff\xff\0\0', 'malformed DX9 bytecode')
    return (struct.pack('<I', len(name))+name.encode('ascii') +
            struct.pack('<III', fixed, dynamic, len(code)//4)+code)


def constants(values, count):
    if isinstance(values, bytes):
        require(len(values) == count*16, 'incomplete raw register block')
        return values
    block = bytearray(count*16)
    used = set()
    for start, data in values.items():
        index = int(start)
        require(len(data) and len(data) % 4 == 0 and all(map(math.isfinite, data)), 'expected float4')
        end = index+len(data)//4
        require(0 <= index < end <= count, 'constant range overflow')
        require(not used.intersection(range(index, end)), 'overlapping constant writes')
        used.update(range(index, end))
        struct.pack_into('<'+'f'*len(data), block, index*16, *data)
    return block


def from_trace(trace, frame, draw, sidecar):
    """Import only draws fully representable by the single-texture fixture ABI."""
    records = runpy.run_path(str(ROOT/'scripts/compare-render-captures.py'))['records']
    matches = [row for row in records(trace, 'dx9') if (row['frame'], row['draw']) == (frame, draw)]
    require(len(matches) == 1, 'expected exactly one matching DX9 draw')
    row = matches[0]
    require(sidecar is not None, 'DX9 JSONL lacks geometry and texels. Supply --sidecar with original inputs.')
    src = json.loads(sidecar.read_text(encoding='utf8'))
    digest = hashlib.sha256(trace.read_bytes()).hexdigest()
    require(src['traceSHA256'] == digest and src['frame'] == frame and src['draw'] == draw,
            'sidecar belongs to a different trace or draw')
    result = draw_fixture(row, src)
    result['provenance'] = dict(traceSHA256=digest, frame=frame, draw=draw,
                                sidecarSHA256=hashlib.sha256(sidecar.read_bytes()).hexdigest())
    return result


def draw_fixture(row, src, raw_registers=False):
    require(src['clearRGBA'] == [0]*4 and src['clearDepth'] == 1 and src['clearStencil'] == 0,
            'only isolated draws on cleared attachments are supported')
    require(row['viewport'][:2] == [0, 0] and row['viewport'][2:] == src['size'], 'unsupported viewport')
    require(row['vs'] in (['vertexlit_and_unlit_generic_vs30', 16, 0],
                          ['vertexlit_and_unlit_generic_vs30', 98320, 0])
            and row['ps'] == ['vertexlit_and_unlit_generic_ps30', 256 if row['vs'][1] == 16 else 7864576, 0],
            'unsupported shader pair')
    expected = dict(primitive=2, base=0, passes=1, target='@default', depth='@default',
                    bias=0, cull=0, samplerMask=1, scissor=[0]*5)
    unsupported = [k for k, v in expected.items() if row[k] != v]
    require(not unsupported, 'unsupported draw state: '+', '.join(unsupported))
    require(int(row['format'], 16) in (0x80005, 0x80205), 'unsupported vertex format')
    require(row['vertices'] == len(src['vertices']) and row['indices'] == len(src['indices']),
            'sidecar geometry size mismatch')
    name, width, height = row['textures']['0']
    require([name, width, height] == src['texture'] and src['mips'] == 1, 'sidecar texture mismatch')
    fmt, u, v, _, small, large, mip, aniso = row['samplers']['0']
    require(fmt in (0, 12) and u in (1, 3, 4) and v in (1, 3, 4) and small == large and small in (1, 2)
            and mip == 0 and aniso == 1, 'unsupported texture or sampler')
    require(row['blend'] in ([0]*6, [5, 6, 1, 5, 6, 1]) and row['alphaFunc'] in (0, 7),
            'unsupported blend or alpha test')
    params = dict(name=row['material'], texture=name, blend=bool(row['blend'][0]), linear=small == 2,
                  address=[u, v], bgra=fmt == 12)
    for k in ('depthFunc', 'depthWrite', 'writeMask', 'srgbRead', 'srgbWrite', 'stencil', 'first'):
        params[k] = row[k]
    if row['alphaFunc']:
        params['alphaRef'] = row['alphaRef']
    result = dict(version=1, size=src['size'], vs=row['vs'], ps=row['ps'], passes=[params],
                  vertices=src['vertices'], indices=src['indices'], textures={name: [width, height, src['rgba']]},
                  provenance=dict(frame=row['frame'], draw=row['draw']))
    for key, count in [('vc', 256), ('pc', 224)]:
        raw = bytes.fromhex(row[key])
        require(len(raw) == count*16, 'incomplete register file '+key)
        result[key] = raw if raw_registers else {'0': list(struct.unpack('<'+'f'*4*count, raw))}
    return result


def fixed_state(p):
    first, depth, write, mask = (p.get('first', 0), p.get('depthFunc', 2),
                                 p.get('depthWrite', True), p.get('writeMask', 15))
    flags = (write, p.get('srgbRead', False), p.get('srgbWrite', False), p.get('bgra', False))
    require(all(v in (0, 1) for v in flags), 'invalid depthWrite, srgbRead, srgbWrite or bgra')
    require(0 <= first <= 65535 and 0 <= depth <= 8 and mask in (0, 7, 8, 15), 'invalid draw state')
    u, v = p.get('address', [3, 3])
    require(u in (1, 3, 4) and v in (1, 3, 4), 'unsupported addressing')
    stencil = p.get('stencil', [0]*8)
    if stencil == [0]*8:
        stencil = [0, 8, 1, 1, 1, 0, 255, 255]
    else:
        require(len(stencil) == 8 and stencil[0] == 1 and all(1 <= op <= 8 for op in stencil[1:5])
                and all(0 <= ref <= 255 for ref in stencil[5:]), 'invalid stencil state')
    return struct.pack('<17I', first, depth, write, mask, *flags[1:], u, v, *stencil)


def menu_probes(folder):
    """Probe recorded offset/storage differences using synthetic geometry and texels.

    The original surfaces and vertex buffers are not present in v1 JSONL traces.
    Retain every full-trace difference and never classify these as captured frames.
    """
    tool = runpy.run_path(str(ROOT/'scripts/compare-render-captures.py'))
    left = folder/'dx9'/'render-dx9.jsonl'
    right = folder/'dx11'/'render-dx11.jsonl'
    report = tool['compare'](left, right)
    require(not set(report['differences']) - {'first', 'samplers'}, 'additional trace differences')
    fixture = json.loads((ROOT/'tests/renderlab/fixtures/unlit_quad.json').read_text())
    fixture['textures'] = {'even': [2, 1, 'cc1939ff127e42ff'], 'odd': [2, 1, 'a2fa15ff904325ff']}
    fixture['passes'] = []
    offset = 0
    frame = None
    for a, b in tool['paired_draws'](left, right):
        require(a and b and a['primitive'] == 2 and a['indices'] > 0 and
                a['vs'] == fixture['vs'] and a['ps'] == fixture['ps'], 'unexpected draw or shader')
        if a['frame'] != frame:
            frame = a['frame']
            offset = 0
        require(a['first'] == offset and b['first'] == 0 and a['base'] == b['base'] == 0,
                'draw is not a shared-IB/sliced-IB offset pair')
        offset += a['indices']
        changed = a['samplers'] != b['samplers']
        if changed:
            require(a['material'] == '__fontpage' and a['samplers']['0'][0] == 0 and
                    b['samplers']['0'][0] == 12 and
                    {**a['samplers'], '0': [12]+a['samplers']['0'][1:]} == b['samplers'],
                    'unsupported sampler difference')
        fixture['passes'].append(dict(name=f"{frame}/{a['draw']} {a['material']}",
                                      texture='odd' if len(fixture['passes']) % 2 else 'even',
                                      first=a['first'], bgra=changed, depthFunc=0, depthWrite=0,
                                      expectChange=True, expectDepth=1))
    fixture['provenance'] = dict(kind='synthetic offset and storage probes', traceReport=report,
                                 sha256=[hashlib.sha256(p.read_bytes()).hexdigest() for p in (left, right)])
    return fixture


def packet(fixture, vcs):
    w, h = fixture['size']
    require(fixture['version'] == 1 and 0 < w <= 4096 and 0 < h <= 4096, 'invalid fixture header')
    draws = fixture['passes']
    require(0 < len(draws) <= 64, 'invalid draw count')
    data = bytearray(struct.pack('<4sIII', b'LIR2', w, h, len(draws)))
    for draw in draws:
        p = {**fixture, **draw}
        for stage in ('vs', 'ps'):
            data += program(vcs, stage, *p[stage])
        width, height, pixels = p['textures'][p['texture']]
        texels = bytes.fromhex(pixels)
        require(0 < width <= 4096 and 0 < height <= 4096 and len(texels) == width*height*4, 'invalid RGBA8')
        require(p.get('blend', 0) in (0, 1, 2) and p.get('linear', 0) in (0, 1), 'invalid blend or filter')
        require(0 <= p.get('alphaRef', 0) <= 255, 'invalid alpha reference')
        data += struct.pack('<6I', width, height, p.get('alphaRef', 0), 'alphaRef' in p,
                            p.get('blend', False), p.get('linear', False))
        data += fixed_state(p)
        data += constants(p['vc'], 256)
        data += constants(p['pc'], 224)
        vertices, indices = p['vertices'], p['indices']
        require(0 < len(vertices) <= 65535 and 0 < len(indices) <= 65535 and len(indices) % 3 == 0
                and min(indices) >= 0 and max(indices) < len(vertices), 'invalid indexed triangle list')
        data += struct.pack('<I', len(vertices))
        for x, y, z, b, g, r, a, u, v in vertices:
            values = x, y, p.get('z', z), b, g, r, a, u, v
            require(all(map(math.isfinite, values)), 'nonfinite vertex')
            data += struct.pack('<3f4B2f', *values)
        data += struct.pack('<I'+'H'*len(indices), len(indices), *indices)
        data += struct.pack('<I', len(texels))+texels
        require(len(data) <= 128 << 20, 'fixture too large')
    return data


def dds(path, w, h, depth=False, bgra=False):
    raw = path.read_bytes()
    require(len(raw) == w*h*4, 'invalid readback size')
    if bgra:
        rgba = bytearray(raw)
        rgba[::4], rgba[2::4] = raw[2::4], raw[::4]
        raw = rgba
    header = bytearray(148)
    struct.pack_into('<4sIIIIIII', header, 0, b'DDS ', 124, 0x100f, h, w, w*4, 0, 1)
    struct.pack_into('<II4s', header, 76, 32, 4, b'DX10')
    struct.pack_into('<I', header, 108, 0x1000)
    struct.pack_into('<5I', header, 128, 45 if depth else 28, 3, 0, 1, 0)
    dst = path.with_suffix('.dds')
    dst.write_bytes(header+raw)
    return dst


def verify(root, fixture, tolerance):
    tools = runpy.run_path(str(ROOT/'scripts/render-diff.py'))
    left, right, errors, depths = [], [], [], []
    for i, draw in enumerate(fixture['passes']):
        for api, seq in [('dx9', left), ('dx11', right)]:
            seq.append(dds(root/api/f'{i}-color.raw', *fixture['size'], bgra=api == 'dx9'))
            pixels = seq[-1].read_bytes()[148:]
            prev = seq[-2].read_bytes()[148:] if i else bytes(len(pixels))
            if 'expectChange' in draw and (pixels != prev) != draw['expectChange']:
                errors.append(f'{api} draw {i} unexpected color transition')
        depth = dds(root/'dx11'/f'{i}-depth.raw', *fixture['size'], depth=True)
        _, plane = tools['read'](depth)
        depths.append(dict(path=str(depth), sha256=hashlib.sha256(depth.read_bytes()).hexdigest()))
        if 'expectDepth' in draw:
            expected = int(round(draw['expectDepth']*0xffffff))
            if abs(plane[:, :, 0].astype('int64')-expected).max() > 1 or (plane[:, :, 1] != draw.get('expectStencil', 0)).any():
                errors.append(f'draw {i} unexpected depth or stencil')
    report = tools['compare'](left, right)
    for i, frame in enumerate(report['frames']):
        frame['name'] = fixture['passes'][i]['name']
        if max(frame['spatial']['maxAbs']) > tolerance:
            errors.append(f'draw {i} color exceeds {tolerance}')
    report.update(depth=depths, errors=errors, tolerance=tolerance, ok=not errors,
                  packetSHA256=hashlib.sha256((root/'packet.bin').read_bytes()).hexdigest())
    (root/'report.json').write_text(json.dumps(report, indent=2), encoding='utf8')
    print('passes', len(left), 'errors', errors, root/'report.json')
    return 2 if errors else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group()
    source.add_argument('--fixture', type=Path, default=ROOT/'tests/renderlab/fixtures/unlit.json')
    source.add_argument('--trace', type=Path)
    source.add_argument('--menu-probes', type=Path, help='probe menu trace offsets and formats on synthetic quads')
    parser.add_argument('--sidecar', type=Path)
    parser.add_argument('--frame', type=int)
    parser.add_argument('--draw', type=int)
    parser.add_argument('--vcs', type=Path, default=ROOT/'build/profiles/dev/windows/x64/release/game/hl2/shaders/fxc')
    parser.add_argument('--exe', type=Path, default=BIN/'render_tests.exe')
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--tolerance', type=int, default=0)
    parser.add_argument('--prepare-only', action='store_true')
    args = parser.parse_args()
    require(0 <= args.tolerance <= 255, 'invalid per-channel tolerance')
    if args.trace:
        require(args.frame is not None and args.draw is not None, 'pass --frame and --draw')
        fixture = from_trace(args.trace, args.frame, args.draw, args.sidecar)
    else:
        require(args.frame is None and args.draw is None and args.sidecar is None, 'expected --trace')
        fixture = menu_probes(args.menu_probes) if args.menu_probes else json.loads(args.fixture.read_text(encoding='utf8'))
    payload = packet(fixture, args.vcs)
    out = args.out.resolve()
    out.mkdir(parents=True)
    (out/'fixture.json').write_text(json.dumps(fixture, indent=2), encoding='utf8')
    (out/'packet.bin').write_bytes(payload)
    if args.prepare_only:
        return 0
    run_packet(out, args.exe)
    return verify(out, fixture, args.tolerance)


def run_packet(out, exe, hardware=False, *, per_draw=False):
    for api in ('dx9', 'dx11'):
        (out/api).mkdir()
    env = dict(os.environ, L4D2_INPUT_REPLAY=str(out))
    env.pop('L4D2_INPUT_HARDWARE', None)
    env.pop('L4D2_INPUT_PER_DRAW', None)
    if per_draw:
        env['L4D2_INPUT_PER_DRAW'] = '1'
    if hardware:
        env['L4D2_INPUT_HARDWARE'] = '1'
    env['PATH'] = str(ROOT/'src/lib/win64/bin')+os.pathsep+env.get('PATH', '')
    subprocess.run([str(exe.resolve()), '--gtest_also_run_disabled_tests',
                    '--gtest_filter=NativeInputReplay.DISABLED_ExternalFixture'], check=True,
                   cwd=ROOT, env=env, timeout=90)


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (OSError, ValueError, TypeError, KeyError, struct.error, subprocess.SubprocessError) as exc:
        sys.exit(str(exc))
