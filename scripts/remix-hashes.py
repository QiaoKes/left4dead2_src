"""Offline Remix hash lookup for stock L4D2 single-frame DXT textures. Requires xxhash."""
import argparse
import csv
import hashlib
import json
import posixpath
import re
import struct
import subprocess
import zlib
from collections import Counter, defaultdict
from pathlib import Path
import xxhash

PERF = Path(__file__).resolve().parents[1] / 'build/perf'
GAME = PERF.parent / 'windows/x64/release/game'
MOD = PERF / 'references/l4d2-rtx-base-mod'
FOLDERS = ['update', 'left4dead2_dlc3', 'left4dead2_dlc2', 'left4dead2_dlc1', 'left4dead2']


def directory(file):
    with file.open('rb') as f:
        sig, version, size = struct.unpack('<III', f.read(12))
        if sig != 0x55aa1234 or version not in (1, 2):
            raise ValueError(file)
        start = 12 if version == 1 else 28
        f.seek(start)
        tree = f.read(size)
    pos = 0

    def token():
        nonlocal pos
        i = tree.index(0, pos)
        value = tree[pos:i].decode('latin1').lower()
        pos = i + 1
        return value

    while ext := token():
        while folder := token():
            while stem := token():
                crc, n, part, offset, length, end = struct.unpack_from('<IHHIIH', tree, pos)
                pos += 18
                if end != 65535 or pos+n > size:
                    raise ValueError(file)
                prefix = tree[pos:pos+n]
                pos += n
                if ext not in ('vtf', 'vmt') or not folder.startswith('materials/'):
                    continue
                chunk = file if part == 0x7fff else file.with_name(f'pak01_{part:03}.vpk')
                if part == 0x7fff:
                    offset += start + size
                yield f'{folder}/{stem}.{ext}', (chunk, offset, length, prefix, crc)
    if pos != size:
        raise ValueError(file)


def levels(data):
    if len(data) < 65 or data[:4] != b'VTF\0':
        return
    major, minor, header, w, h, flags, frames = struct.unpack_from('<IIIHHIH', data, 4)
    fmt, count, thumb, tw, th = struct.unpack_from('<IBIBB', data, 52)
    if (major != 7 or fmt not in (13, 14, 15, 20) or flags & 0x4000 or frames != 1 or
            not w or not h or not 1 <= count <= max(w, h).bit_length() or
            (minor >= 2 and struct.unpack_from('<H', data, 63)[0] != 1)):
        return
    block = 8 if fmt in (13, 20) else 16
    if minor >= 3:
        n = struct.unpack_from('<I', data, 68)[0]
        if header < 80 + 8*n or header > len(data):
            return
        images = [struct.unpack_from('<I', data, i+4)[0] for i in range(80, 80+8*n, 8)
                  if data[i:i+4] == b'\x30\0\0\0']
        if len(images) != 1 or images[0] < header:
            return
        at = images[0]
    else:
        if tw and th and thumb != 13:
            return
        at = header + ((tw+3)//4)*((th+3)//4)*8
    for mip in reversed(range(count)):
        x, y = max(1, w >> mip), max(1, h >> mip)
        end = at + ((x+3)//4)*((y+3)//4)*block
        if end > len(data):
            raise ValueError('truncated VTF')
        yield mip, x, y, fmt, memoryview(data)[at:end]
        at = end


def water_hash(name):
    # l4d2-rtx 1fc8ded6, utils::string_hash32 on the Source material name.
    h = 2166136261
    for c in name.encode('latin1'):
        h = ((h ^ c) * 16777619) & 0xffffffff
    return f'{h:016X}'


def texture_refs(text):
    text = re.sub(r'//[^\r\n]*', '', text.lower())
    for field, value in re.findall(r'(?:^|[\s{])"?(\$[\w]+)"?\s+"?([^"\s{}]+)', text):
        name = value.replace('\\', '/').removesuffix('.vtf')
        yield field, 'materials/'+name+'.vtf'


def inspect_dds(data, blob):
    if hashlib.sha1(f'blob {len(data)}\0'.encode()+data).hexdigest() != blob:
        raise ValueError('Invalid git object '+blob)
    if len(data) < 148 or data[:8] != b'DDS |\0\0\0' or data[84:88] != b'DX10':
        raise ValueError('Unexpected DDS header '+blob)
    h, w, _, _, count = struct.unpack_from('<5I', data, 12)
    fmt, dimension, misc, array = struct.unpack_from('<4I', data, 128)
    if (fmt not in (80, 83, 98) or dimension != 3 or misc & 4 or array != 1 or
            not w or not h or not 1 <= count <= max(w, h).bit_length()):
        raise ValueError('Unexpected DDS layout '+blob)
    blocks = sum(((max(1, w >> i)+3)//4)*((max(1, h >> i)+3)//4) for i in range(count))
    if len(data) != 148 + blocks*(8 if fmt == 80 else 16):
        raise ValueError('Bad DDS size '+blob)
    return dict(width=w, height=h, mips=count, dxgi=fmt, size=len(data))


def dds_headers(blobs):
    result = {}
    with subprocess.Popen(['git', '-C', MOD, 'cat-file', '--batch'],
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE) as proc:
        for path, blob in blobs.items():
            if not path.endswith('.dds'):
                continue
            proc.stdin.write((blob+'\n').encode())
            proc.stdin.flush()
            header = proc.stdout.readline().split()
            if len(header) != 3 or header[1] != b'blob':
                raise ValueError('Missing DDS '+path)
            data = proc.stdout.read(int(header[2]))
            if proc.stdout.read(1) != b'\n':
                raise ValueError('Truncated object '+path)
            result[path] = inspect_dds(data, blob)
        proc.stdin.close()
    if proc.returncode:
        raise RuntimeError('git cat-file failed')
    return result


def layer_data(path, text):
    # The checked-in ASCII export uses one prim declaration per line.
    stack, refs, params, ids = [], [], [], set()
    for number, line in enumerate(text.splitlines(), 1):
        decl = re.match(r'^(\s*)(?:def|over|class)\s+(?:\w+\s+)?"([^"]+)"', line)
        if decl:
            indent = len(decl[1])
            while stack and stack[-1][0] >= indent:
                stack.pop()
            stack.append((indent, decl[2]))
        prim = '/'.join(name for _, name in stack)
        match = re.search(r'(?:^|/)mat_([a-fA-F0-9]{16})(?:/|$)', prim)
        key = match[1].upper() if match else ''
        if key:
            ids.add(key)
        field = re.search(r'\binputs:([\w:]+)\s*=\s*(.*)', line)
        role = field[1] if field else ''
        if field:
            params.append(dict(line=number, prim=prim, hash=key, field=role,
                               value=field[2].removesuffix(' (').strip()))
        for ref in re.findall(r'@([^@\r\n]+)@', line):
            dest = posixpath.normpath(posixpath.join(posixpath.dirname(path), ref))
            refs.append(dict(line=number, prim=prim, hash=key, field=role, target=dest))
    found = {k.upper() for k in re.findall(r'\bmat_([a-fA-F0-9]{16})\b', text)}
    if found != ids:
        raise ValueError(f'Unexpected material declarations in {path}: {found ^ ids}')
    return dict(ids=sorted(ids), refs=refs, inputs=params,
                lights=len(re.findall(r'\bdef \w+Light\b', text)),
                meshes=len(re.findall(r'\bdef Mesh\b', text)))


def inventory(git, revision):
    root = 'mods/l4d2rtx/'
    blobs = {}
    for line in git('ls-tree', '-r', revision, '--', root).splitlines():
        meta, path = line.split('\t', 1)
        blobs[path.removeprefix(root)] = meta.split()[-1]
    layers = {p: layer_data(p, git('show', f'{revision}:{root}{p}'))
              for p in blobs if p.endswith('.usda')}
    targets, uses = defaultdict(list), defaultdict(list)
    for path, layer in layers.items():
        for key in layer['ids']:
            targets[key].append(path)
        for ref in layer['refs']:
            uses[ref['target']].append(dict(layer=path, **ref))
    reachable, pending = set(), ['mod.usda']
    while pending:
        path = pending.pop()
        if path in reachable:
            continue
        reachable.add(path)
        pending.extend(r['target'] for r in layers[path]['refs'] if r['target'] in layers)
    for path, layer in layers.items():
        layer['reachable'] = path in reachable
    return dict(targets=targets, layers=layers, blobs=blobs, uses=uses, dds=dds_headers(blobs),
                external=sorted(set(uses)-set(blobs)),
                missingDDS=sorted(p for p in uses if p.lower().endswith('.dds') and p not in blobs),
                unusedDDS=sorted(p for p in blobs if p.endswith('.dds') and p not in uses))


def export_tables(report):
    docs = PERF.parents[1] / 'docs'
    def write(name, columns, rows):
        with (docs / ('remix-'+name+'.csv')).open('w', newline='', encoding='utf-8') as out:
            writer = csv.writer(out, lineterminator='\n')
            writer.writerow(columns.split())
            writer.writerows(rows)
    matches = defaultdict(list)
    for row in report['matches']:
        matches[row['hash']].append(row)
    report['ambiguous'] = sorted(k for k, rows in matches.items() if len(rows) > 1)
    write('identities', 'hash layers method stock mip source crc32 directBaseVMT otherDirectVMT',
          ((k, '|'.join(layers), r.get('method'), r.get('vtf', r.get('vmt')), r.get('mip'),
            r.get('source'), r.get('crc'), '|'.join(r.get('baseReferences', [])),
            '|'.join(r.get('otherReferences', [])))
           for k, layers in sorted(report['targets'].items()) for r in matches.get(k, [{}])))
    write('dds', 'dds gitBlob width height mips dxgi bytes layer line prim hash input',
          ((p, blob, *report['dds'][p].values(), r.get('layer'), r.get('line'),
            r.get('prim'), r.get('hash'), r.get('field'))
           for p, blob in report['blobs'].items() if p.endswith('.dds')
           for r in report['uses'].get(p, [{}])))
    write('layers', 'layer reachableFromMod meshes lights ids inputs references',
          ((p, item['reachable'], item['meshes'], item['lights'], len(item['ids']),
            len(item['inputs']), '|'.join(dict.fromkeys(r['target'] for r in item['refs'])))
           for p, item in report['layers'].items()))
    write('inputs', 'layer line prim hash input authoredValue',
          ((p, r['line'], r['prim'], r['hash'], r['field'], r['value'])
           for p, item in report['layers'].items() for r in item['inputs']))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--all', action='store_true', help='Index all USDA layers and DDS references')
    args = parser.parse_args()
    def git(*args):
        return subprocess.check_output(['git', '-C', MOD, *args]).decode()
    revision = git('rev-parse', 'HEAD').strip()
    catalog = inventory(git, revision) if args.all else {'targets': {}}
    targets = catalog['targets']
    for layer in (() if args.all else ('hq_world', 'hq_props')):
        text = git('show', f'{revision}:mods/l4d2rtx/{layer}.usda')
        for key in re.findall(r'over "mat_([0-9a-fA-F]{16})"', text):
            targets[key.upper()] = layer
    files = {}
    for folder in FOLDERS:
        for key, entry in directory(GAME / folder / 'pak01_dir.vpk'):
            files.setdefault(key, entry)
    report = dict(revision=revision, **catalog, matches=[], courtyard=[], counts=Counter())
    bases, other = defaultdict(set), defaultdict(set)
    current = stream = None
    try:
        for key, (chunk, offset, length, prefix, crc) in sorted(files.items(), key=lambda item: item[1][:2]):
            if current != chunk:
                if stream:
                    stream.close()
                current, stream = chunk, chunk.open('rb')
            stream.seek(offset)
            data = prefix + stream.read(length)
            if zlib.crc32(data) != crc:
                raise ValueError(key)
            if key.endswith('.vmt'):
                text = data.decode('latin1')
                if args.all:
                    digest = water_hash(key[len('materials/'):-4])
                    if 'comp_water.usda' in targets.get(digest, []):
                        report['matches'].append(dict(hash=digest, method='fnv1a32', vmt=key,
                                                      source=chunk.relative_to(GAME).as_posix(), crc=f'{crc:08x}'))
                for field, texture in texture_refs(text):
                    if field == '$basetexture':
                        bases[texture].add(key)
                    elif args.all and texture in files:
                        other[texture].add(field+'='+key)
                continue
            report['counts']['vtf'] += 1
            for mip, w, h, fmt, pixels in levels(data):
                if mip == 0:
                    report['counts']['scanned'] += 1
                report['counts']['mips'] += 1
                for method in ('xxh3_64', 'xxh64'):
                    digest = getattr(xxhash, method+'_hexdigest')(pixels).upper()
                    floor = key == 'materials/concrete/concrete_floor_02.vtf'
                    if digest in targets or floor:
                        row = dict(hash=digest, method=method, vtf=key, mip=mip, width=w, height=h,
                                   format=fmt, source=chunk.relative_to(GAME).as_posix(), crc=f'{crc:08x}')
                        if floor:
                            report['courtyard'].append(row)
                        if digest in targets:
                            report['matches'].append(row)
    finally:
        if stream:
            stream.close()
    for row in report['matches']:
        if 'vtf' in row:
            row['baseReferences'] = sorted(bases[row['vtf']])
            if args.all:
                row['otherReferences'] = sorted(other[row['vtf']])
    report['unmatched'] = sorted(set(targets)-{r['hash'] for r in report['matches']})
    if args.all:
        export_tables(report)
    output = 'remix-all-audit.json' if args.all else 'remix-hashes.json'
    (PERF / output).write_text(json.dumps(report, indent=2)+'\n', encoding='utf-8')
    print(report['counts'], len(report['matches']), 'matches,', len(report['unmatched']), 'unmatched')
    for r in report['matches']:
        print(r['hash'], r['method'], r.get('mip'), r.get('vtf', r.get('vmt')))
    if args.all and any(report[k] for k in ('unmatched', 'ambiguous', 'unusedDDS', 'missingDDS')):
        raise SystemExit('Review incomplete or ambiguous entries in '+output)


if __name__ == '__main__':
    main()
