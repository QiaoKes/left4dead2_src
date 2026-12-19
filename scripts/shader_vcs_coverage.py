"""Audit every PC VCS under hl2/shaders against the generated native SM5 table."""
import argparse
from collections import defaultdict
from hashlib import sha256
import json
import lzma
import math
from pathlib import Path
import re
import struct

from shader_audit import ROOT, STD, TABLE, dimensions
from shader_pack import ROW
from shader_vcs import decode_vcs, require


def manifest(data):
    keys = defaultdict(set)
    _, separator, body = data.decode('ascii').replace('\r\n', '\n').partition(
        'static const Variant kVariants[] = {\n')
    require(separator and body.endswith('\n};\n'), 'invalid SM5 table')
    for row in body[:-4].splitlines():
        match = ROW.fullmatch(row.strip())
        require(match, 'invalid SM5 row: ' + row[:100])
        stage, name, fixed, dynamic, _, _ = match.groups()
        entries = keys[('vs' if stage == 'true' else 'ps', name)]
        pair = int(fixed), int(dynamic)
        require(pair not in entries, 'duplicate SM5 key: ' + name)
        entries.add(pair)
    require(keys, 'empty SM5 table')
    return keys


def decode(data):
    version, total, stride, _, _, reference, _ = struct.unpack_from('<7I', data)
    require(0 < stride <= total and not total % stride, 'invalid VCS stride')
    if version == 6:
        # Use the file's own stride. Local .inc limits must never filter retail keys.
        groups, aliases, _ = decode_vcs(data, {'stride': dict(kind='dynamic', maximum=stride-1)})
    else:
        # vertexshaderdx8.cpp v4 uses absolute offsets, -1 denotes a skipped combo.
        require(version == 4, f'unsupported VCS version {version}')
        start = 28 + reference
        end = start + total * 8
        require(end <= len(data), 'truncated v4 dictionary')
        groups, aliases = defaultdict(list), {}
        for i, (pos, size) in enumerate(struct.iter_unpack('<iI', data[start:end])):
            if pos == -1:
                continue
            require(end <= pos and size and pos+size <= len(data), 'invalid v4 record')
            groups[i-i % stride].append(i % stride)
    return version, total, stride, groups, aliases


def layout(inc, total, stride):
    if not inc.is_file():
        return 'missing .inc'
    try:
        dims = dimensions(inc)
    except (ValueError, KeyError) as error:
        return str(error)
    if math.prod(d['maximum']+1 for d in dims.values() if d['kind'] == 'dynamic') != stride:
        return 'stride mismatch'
    if math.prod(d['maximum']+1 for d in dims.values()) != total:
        return 'total mismatch'
    return 'matched'


def audit(root, table, includes):
    data = table.read_bytes()
    registry = manifest(data)
    generated = sum(map(len, registry.values()))
    rows, seen = {}, set()
    for path in sorted(root.rglob('*'), key=lambda p: p.as_posix().lower()):
        if not path.is_file() or path.suffix.lower() != '.vcs':
            continue
        label = path.relative_to(root).as_posix()
        name = path.stem.lower()
        suffix = re.search(r'_(vs|ps)\d+b?$', name)
        stage = suffix[1] if suffix else {'vsh': 'vs', 'psh': 'ps'}.get(path.parent.name.lower())
        identity = stage, name
        require(identity not in seen, f'ambiguous VCS program {label}')
        seen.add(identity)
        registered = registry.pop(identity, set())
        row = rows[label] = dict(stage=stage, name=name, registered=len(registered))
        try:
            raw = path.read_bytes()
            row['sha256'] = sha256(raw).hexdigest()
            version, total, stride, groups, aliases = decode(raw)
        except (ValueError, OSError, EOFError, struct.error, lzma.LZMAError) as error:
            row.update(layout='unreadable', error=str(error))
            continue
        valid = sum(map(len, groups.values())) + sum(len(groups[k]) for k in aliases.values())
        extras = sorted((s, d) for s, d in registered if d not in groups.get(aliases.get(s, s), ()))
        covered = len(registered) - len(extras)
        status = layout(includes / (name + '.inc'), total, stride) if stage else 'unknown stage'
        row.update(version=version, total=total, stride=stride, aliases=len(aliases), layout=status,
                   valid=valid, covered=covered, missing=valid-covered, not_in_vcs=extras)
    require(rows, f'no VCS files under {root}')
    absent = [k for k, row in rows.items() if not row['registered']]
    unknown = [k for k, row in rows.items() if row['layout'] != 'matched']
    summary = dict(programs=len(rows), missing_programs=len(absent), unknown_layouts=len(unknown),
                   complete_programs=sum(row.get('missing') == 0 and bool(row['registered']) for row in rows.values()),
                   partial_programs=sum(bool(row.get('missing') and row['registered']) for row in rows.values()),
                   unreadable=sum('error' in row for row in rows.values()), generated=generated,
                   generated_only_programs=len(registry),
                   matched_layout_covered=sum(row['covered'] for row in rows.values() if row['layout'] == 'matched'))
    for key in ('valid', 'covered', 'missing'):
        summary[key] = sum(row.get(key, 0) for row in rows.values())
    summary['unverified_generated'] = generated - summary['covered']
    summary['strict_ok'] = not (absent or unknown or registry or summary['missing'] or summary['unverified_generated'])
    return dict(summary=summary, table_sha256=sha256(data).hexdigest(), missing_programs=absent,
                unknown_layouts=unknown, generated_only={f'{s}/{n}': sorted(k) for (s, n), k in registry.items()},
                programs=rows)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--vcs', type=Path, default=ROOT/'build/profiles/dev/windows/x64/release/game/hl2/shaders')
    parser.add_argument('--table', type=Path, default=TABLE)
    parser.add_argument('--includes', type=Path, default=STD/'fxctmp9')
    parser.add_argument('--out', type=Path, default=ROOT/'build/official-vcs-coverage.json')
    parser.add_argument('--strict', action='store_true', help='fail for gaps, extra keys or unverified layouts')
    args = parser.parse_args(argv)
    result = audit(args.vcs, args.table, args.includes)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(result['summary']))
    return int(args.strict and not result['summary']['strict_ok'])


if __name__ == '__main__':
    raise SystemExit(main())
