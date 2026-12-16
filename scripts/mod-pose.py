"""Extract local skeletons from read-only PC MDL/VPK inputs for ModPose.*.

The fixture contains bind positions, synthetic Quaternion48S encodings of
bind rotations, parent indices, bone flags and local attachment transforms.
It does not claim to replay animation clips, virtual-model remaps or IK.
"""
import argparse
import fnmatch
import math
from pathlib import Path
import struct

from shader_scan import archive, unpack, read_at, require


def compress(q):
    norm = math.sqrt(sum(x*x for x in q))
    require(0.999 < norm < 1.001, 'non-unit bind rotation')
    last = max(range(4), key=lambda i: abs(q[i]))
    first = (last + 1) % 4
    signs = (first >> 1, first & 1, int(q[last] < 0))
    return [min(32767, max(0, round(q[(first+i) % 4] * 23168) + 16384)) | (sign << 15)
            for i, sign in enumerate(signs)]


def extract(data):
    # studio.h PC disk layout. Keep local indices even for included models.
    require(len(data) >= 248 and data[:4] == b'IDST', 'invalid studio header')
    version, = struct.unpack_from('<i', data, 4)
    size, = struct.unpack_from('<i', data, 76)
    require(44 <= version <= 49 and 248 <= size <= len(data), 'invalid version or size')
    count, base = struct.unpack_from('<ii', data, 156)
    attachments, start = struct.unpack_from('<ii', data, 240)
    require(1 <= count <= 128 and 248 <= base <= size-count*216, 'invalid bone table')
    require(0 <= attachments <= 65535 and (not attachments or 248 <= start <= size-attachments*92),
            'invalid attachment table')
    bones, points = [], []
    for n in range(count):
        offset = base + n*216
        parent, = struct.unpack_from('<i', data, offset+4)
        flags, = struct.unpack_from('<I', data, offset+160)
        pose = struct.unpack_from('<7f', data, offset+32)
        require(-1 <= parent < n and all(map(math.isfinite, pose)), f'invalid bone {n}')
        bones.append((parent, flags, *pose[:3], *compress(pose[3:])))
    for n in range(attachments):
        flags, bone, *matrix = struct.unpack_from('<Ii12f', data, start+n*92+4)
        require(0 <= bone < count and all(map(math.isfinite, matrix)), f'invalid attachment {n}')
        points.append((bone, flags, *matrix))
    return bones, points


def models(source, patterns):
    if source.suffix.lower() == '.mdl':
        with source.open('rb') as f:
            yield source.name, read_at(f, 0, source.stat().st_size)
        return
    require(source.suffix.lower() == '.vpk', 'expected .mdl or .vpk')
    for name, entry in archive(source):
        if name.endswith('.mdl') and any(fnmatch.fnmatchcase(name, p) for p in patterns):
            yield name, unpack(entry)


def write_cases(source, output, patterns):
    from tempfile import NamedTemporaryFile
    require(output.suffix == '.pose', 'output requires .pose extension')
    output.parent.mkdir(parents=True, exist_ok=True)
    total = nb = na = 0
    with NamedTemporaryFile(mode='w', encoding='utf8', delete=False, dir=output.parent) as f:
        tmp = Path(f.name)
    try:
        with tmp.open('w', encoding='utf8') as f:
            f.write('L4D2POSE1\n')
            for name, data in models(source, patterns):
                try:
                    bones, points = extract(data)
                except ValueError as err:
                    raise ValueError(f'{name}: {err}') from err
                f.write(f'{len(bones)} {len(points)} {name!r}\n')
                for row in bones + points:
                    f.write(' '.join(map(str, row))+'\n')
                total += 1
                nb += len(bones)
                na += len(points)
            require(total, 'no matching models')
            f.write('0 0\n')
        tmp.replace(output)
    finally:
        tmp.unlink(missing_ok=True)
    return total, nb, na


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--match', action='append', help='VPK model glob, repeatable')
    args = parser.parse_args()
    print('models, bones, attachments:', write_cases(args.source, args.output, args.match or ['*.mdl']))
