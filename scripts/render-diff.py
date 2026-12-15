"""Deterministic per-channel, tile, and temporal comparison of paired render outputs."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import sys

import numpy as np
from PIL import Image


def read(path):
    if path.suffix.lower() != '.dds':
        with Image.open(path) as img:
            if img.mode not in ('RGB', 'RGBA', 'L', 'I;16', 'F'):
                raise ValueError(f'{path}: unsupported channel layout {img.mode}')
            pixels = np.array(img)
            return img.mode, pixels if pixels.ndim == 3 else pixels[..., None]
    raw = path.read_bytes()
    if len(raw) < 128 or raw[:4] != b'DDS ' or struct.unpack_from('<I', raw, 4)[0] != 124:
        raise ValueError('invalid DDS')
    h, w = struct.unpack_from('<II', raw, 12)
    if not w or not h or struct.unpack_from('<I', raw, 28)[0] > 1:
        raise ValueError('expected a single 2D subresource')
    fourcc = raw[84:88]
    offset = 128
    if fourcc == b'DX10':
        offset = 148
        fmt, dim, flags, count, _ = struct.unpack_from('<5I', raw, 128)
        if dim != 3 or count != 1 or flags & 4:
            raise ValueError('array/cube replay output not supported')
    elif fourcc == b'\0'*4:
        masks = struct.unpack_from('<5I', raw, 88)
        fmt = {(32,255,65280,16711680,4278190080):28,
               (32,16711680,65280,255,4278190080):87}.get(masks)
    else:
        fmt = {113:10,114:41,116:2}.get(struct.unpack_from('<I', raw, 84)[0])
    if fmt in (44,45):
        packed = np.frombuffer(raw, '<u4', offset=offset).reshape(h,w)
        # Keep integer depth codes and stencil separate. Never compare a packed
        # D24S8 difference as a single intensity.
        return 'D24S8', np.stack((packed & 0xffffff, packed >> 24), axis=2)
    formats = {2:('<f4',4),10:('<f2',4),28:('u1',4),29:('u1',4),40:('<f4',1),
               41:('<f4',1),55:('<u2',1),56:('<u2',1),87:('u1',4),91:('u1',4)}
    if fmt not in formats:
        raise ValueError(f'unsupported DXGI format {fmt}')
    dtype, channels = formats[fmt]
    return f'DXGI-{fmt}', np.frombuffer(raw, dtype, offset=offset).reshape(h,w,channels)


def stats(error):
    h,w,c = error.shape
    peak = error.max(axis=2)
    y,x = np.unravel_index(peak.argmax(),peak.shape)
    changed = peak != 0
    # Include partial tiles, but normalize by their actual size.
    ys, xs = np.arange(0,h,64), np.arange(0,w,64)
    totals = np.add.reduceat(np.add.reduceat(peak,ys,axis=0),xs,axis=1)
    mean = totals / np.outer(np.minimum(64,h-ys),np.minimum(64,w-xs))
    r,s = np.unravel_index(mean.argmax(),mean.shape)
    return dict(changedPixels=int(changed.sum()), meanAbs=error.mean(axis=(0,1)).tolist(),
                maxAbs=error.max(axis=(0,1)).tolist(), p99Peak=float(np.quantile(peak,.99)),
                peakXY=[int(x),int(y)] if changed.any() else None,
                worstTileXY=[int(xs[s]),int(ys[r])] if changed.any() else None,
                worstTileMean=float(mean[r,s]))


def compare(left, right):
    rows = []
    if len(left) != len(right) or not left:
        raise ValueError('expected equal nonempty frame lists')
    previous = None
    for ref, test in zip(left,right):
        fmt,a = read(ref)
        other,b = read(test)
        if fmt != other or a.shape != b.shape:
            raise ValueError(f'incompatible inputs {fmt} {a.shape} vs {other} {b.shape}')
        if not np.isfinite(a).all() or not np.isfinite(b).all():
            raise ValueError('nonfinite input')
        delta = b.astype(np.float64)-a.astype(np.float64)
        item = dict(paths=[str(ref),str(test)], format=fmt, shape=list(a.shape),
                    sha256=[hashlib.sha256(p.read_bytes()).hexdigest() for p in (ref,test)],
                    spatial=stats(np.abs(delta)))
        if previous is not None:
            if previous.shape != delta.shape or rows[-1]['format'] != fmt:
                raise ValueError('sequence layout changed')
            item['temporal'] = stats(np.abs(delta-previous))
        rows.append(item)
        previous = delta
    return dict(frames=rows, identical=all(r['spatial']['changedPixels']==0 for r in rows))


if __name__ == '__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--reference', nargs='+', required=True, type=Path)
    parser.add_argument('--candidate', nargs='+', required=True, type=Path)
    parser.add_argument('--output', required=True, type=Path)
    args=parser.parse_args()
    try:
        result=compare(args.reference,args.candidate)
        with args.output.open('x',encoding='utf8') as out:
            json.dump(result,out,indent=2,allow_nan=False)
        print('frames', len(result['frames']), 'changed pixels', [r['spatial']['changedPixels'] for r in result['frames']])
        sys.exit(0 if result['identical'] else 2)
    except (OSError,ValueError,struct.error) as exc:
        sys.exit(str(exc))
