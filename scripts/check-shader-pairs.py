"""Recheck captured PC stage pairs against the current offline FXC output."""
import argparse
import functools
import json
from pathlib import Path
import re
import sys

from shader_audit import TABLE


@functools.lru_cache(None)
def signature(header, side):
    source = header.read_text(encoding='ascii', errors='replace')
    block = source.split(f'// {side} signature:', 1)
    if len(block) != 2:
        raise ValueError(f'{header}: missing {side} signature')
    fields = {}
    for line in block[1].splitlines()[1:]:
        if not line.startswith('//'):
            break
        if 'signature:' in line:
            break
        parts = line.split()
        if len(parts) < 7 or not parts[2].isdigit():
            continue
        _, name, index, mask, register, system, fmt, *used = parts
        if not register.isdigit() or not re.fullmatch('[xyzw]+', mask):
            raise ValueError('unexpected FXC signature row ' + line)
        if side == 'Input' and not used:
            continue
        key = name.upper(), int(index)
        if key in fields:
            raise ValueError('duplicate semantic ' + line)
        fields[key] = (register, system, fmt, set(used[0] if side == 'Input' else mask))
    if side == 'Output' and ('SV_POSITION', 0) not in fields:
        raise ValueError(f'{header}: missing VS position')
    return fields


def compare(vs, ps):
    outputs = signature(vs, 'Output')
    issues = []
    for key, spec in signature(ps, 'Input').items():
        if spec[1] in ('FFACE', 'PRIMID', 'SAMPLE'):
            continue
        provided = outputs.get(key)
        if not provided or provided[:3] != spec[:3] or not spec[3] <= provided[3]:
            issues.append('%s%d' % key)
    return issues


def check(table, logs, modeled=None):
    pattern = r'^\s*\{(true|false), "(\w+)", (\d+), (\d+), \{(\w+),'
    symbols = {(kind == 'true', name, int(fixed), int(dynamic)): symbol
               for kind, name, fixed, dynamic, symbol in re.findall(pattern, table.read_text(), re.M)}
    pairs = {}
    if modeled:
        rows = json.loads(modeled.read_text(encoding='utf8'))['pairs']
        if not rows:
            raise ValueError('empty material pair set')
        for row in rows:
            vertex, pixel = row['keys']
            key = (True, *vertex), (False, *pixel)
            pairs[key] = dict(keys=key, material=row['material'])
    for log in logs:
        with log.open(encoding='utf8', errors='replace') as stream:
            for n, line in enumerate(stream, 1):
                if not re.search('DX11: (failed|submitted) ', line):
                    continue
                match = re.search(r'VS (\w+)\[(\d+),(-?\d+)\] PS (\w*)\[(\d+),(-?\d+)\]', line)
                if not match:
                    raise ValueError(f'{log}:{n} invalid program key')
                v, a, b, p, c, d = match.groups()
                if not p:
                    continue
                key = (True, v.lower(), int(a), 0 if b == '-1' else int(b)), (False, p.lower(), int(c), int(d))
                row = pairs.setdefault(key, dict(keys=key))
                if 'log' not in row:
                    row.update(log=str(log), line=n)
    for key, row in pairs.items():
        vs, ps = (symbols.get(k) for k in key)
        missing = [name for name, value in [('VS', vs), ('PS', ps)] if not value]
        issues = missing or compare(table.with_name(vs+'.h'), table.with_name(ps+'.h'))
        row.update(symbols=[vs, ps], errors=issues)
    if not pairs:
        raise ValueError('no paired draws')
    return dict(count=len(pairs), failed=sum(bool(r['errors']) for r in pairs.values()), pairs=list(pairs.values()))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--table', type=Path, default=TABLE)
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--modeled', type=Path, help='material_exec.py JSON')
    parser.add_argument('logs', nargs='*', type=Path)
    args = parser.parse_args()
    try:
        result = check(args.table, args.logs, args.modeled)
        with args.out.open('x', encoding='utf8') as out:
            json.dump(result, out, indent=2)
        print('pairs', result['count'], 'incompatible', result['failed'])
        sys.exit(2 if result['failed'] else 0)
    except (OSError, ValueError) as exc:
        sys.exit(str(exc))
