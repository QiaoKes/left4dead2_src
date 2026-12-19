"""Compare frozen infected DX9 parameters to PC v6 VCS without promoting any keys."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
import json
from math import prod
from pathlib import Path
import re
import struct
import subprocess
import tempfile

from shader_audit import ROOT, STD, decode, dimensions, source_map
from shader_migrate import find_fxc
from shader_pack import ROW
from shader_vcs import decode_vcs, require

MODELS = {'ps20': ('ps_2_0', 0xffff0201), 'ps20b': ('ps_2_b', 0xffff0201),
          'ps30': ('ps_3_0', 0xffff0300), 'vs30': ('vs_3_0', 0xfffe0300)}


def constants(data, version):
    require(len(data) >= 28, 'short CTAB header')
    size, _, target, count, offset, _, _ = struct.unpack_from('<7I', data)
    require(size == 28 and target == version and offset+20*count <= len(data), 'bad CTAB header')
    table = {}
    for i in range(count):
        name, kind, slot, width, _, _, _ = struct.unpack_from('<I4HII', data, offset+i*20)
        end = data.find(b'\0', name)
        require(end > name and kind <= 3 and width, 'bad CTAB binding')
        symbol = data[name:end].decode('ascii')
        require(symbol not in table, 'duplicate CTAB binding')
        table[symbol] = [kind, slot, width]
    return table


def signature(data, version):
    require(len(data) >= 8 and len(data) % 4 == 0, 'bad DX9 length')
    require(struct.unpack_from('<I', data)[0] == version, 'wrong DX9 version')
    instructions, table, declarations = sha256(), None, []
    pos = 4
    while pos < len(data):
        word, = struct.unpack_from('<I', data, pos)
        op = word & 0xffff
        if op == 0xffff:
            require(word == 0xffff and pos+4 == len(data), 'bad DX9 end marker')
            return dict(bindings=table, declarations=sorted(declarations),
                        instructions=instructions.hexdigest())
        length = (word >> 16) & 32767 if op == 0xfffe else (word >> 24) & 15
        end = pos+4*(length+1)
        require(end <= len(data), 'truncated DX9 token')
        if op == 0xfffe:
            if data[pos+4:end].startswith(b'CTAB'):
                require(table is None, 'duplicate CTAB')
                table = constants(data[pos+8:end], version)
        else:
            instructions.update(data[pos:end])
            if op == 31:  # DCL, keep the declaration and full destination mask.
                require(length == 2, 'bad DCL')
                declarations.append(data[pos+4:end].hex())
        pos = end
    raise ValueError('missing DX9 end marker')


def compile_dx9(fxc, source, model, values, output):
    # devtools/bin/fxc_prep.pl targets ps_2_b even for SHADER_MODEL_PS_2_0.
    profile = 'ps_2_b' if model == 'ps_2_0' else model
    flags = ['/nologo', '/T', profile, '/DSHADER_MODEL_'+model.upper()+'=1']
    flags.extend(f'/D{k}={v}' for k, v in values.items())
    proc = subprocess.run([fxc, *flags, '/Fo', output, source], cwd=STD, capture_output=True)
    diagnostics = (proc.stdout+proc.stderr).decode('utf8', errors='replace')
    if proc.returncode:
        raise RuntimeError(diagnostics)
    return output.read_bytes(), diagnostics.count('warning X')


def observed(logs):
    seen = set()
    for log in logs:
        with log.open(encoding='utf8', errors='replace') as f:
            for line in f:
                if 'DX11: submitted ' not in line:
                    continue
                for name, s, d in re.findall(r'(infected_\w+)\[(-?\d+),(-?\d+)\]', line.lower()):
                    require(name.removeprefix('infected_') in MODELS, 'unexpected program '+name)
                    seen.add((name, int(s), 0 if '_vs' in name and d == '-1' else int(d)))
    require(not logs or seen, 'no submitted infected keys in logs')
    return seen


def registered_keys(text):
    """Restrict the review to programs with an unresolved retail static space."""
    keys = {}
    for line in text.splitlines():
        if not re.search(r'"infected_(?:ps20b?|ps30|vs30)"', line):
            continue
        match = ROW.fullmatch(line.strip())
        require(match is not None, 'invalid infected registration')
        vertex, name, fixed, dynamic, symbol, _ = match.groups()
        require((vertex == 'true') == name.endswith('_vs30'), 'wrong infected stage')
        key = name, int(fixed), int(dynamic)
        require(key not in keys, 'duplicate infected registration')
        keys[key] = symbol
    require(keys, 'no registered infected keys')
    return keys


def eye_glow_selection(assembly):
    """Recognize a literal DX9 cmp selecting c6.x. Never relax signature checks."""
    # common_infected_fxc.h assigns diffuseLighting to TEXCOORD5. Only
    # recognize the straight-line sequence present in the retail shaders.
    lines = [line.partition('//')[0].strip() for line in assembly.splitlines()]
    ops = [line.replace(',', '').split() for line in lines if line]
    if any(op[0].startswith(('if', 'else', 'call', 'loop', 'rep', 'break', '(', 'ret'))
           or '[' in ''.join(op) for op in ops):
        return None
    inputs = [op[1].split('.')[0] for op in ops if len(op) == 2 and
              (op[0] == 'dcl_texcoord5' or op == ['dcl', 't5.xyz'])]
    if len(inputs) != 1:
        return None
    reg, = inputs
    reads = [i for i, op in enumerate(ops) if not op[0].startswith('dcl')
             and re.search(r'\b' + re.escape(reg) + r'\b', ' '.join(op))]
    if len(reads) != 1 or reads[0]+2 >= len(ops):
        return None
    i, = reads
    dp3, add, cmp = ops[i:i+3]
    if len(dp3) != 4 or dp3[0] != 'dp3' or dp3[2] != reg:
        return None
    dst = dp3[1]
    if (add != ['add', dst, dst, dst] or len(cmp) != 5 or
            cmp != ['cmp', dst, cmp[2], dst, 'c6.x'] or cmp[2] == dst):
        return None
    cond = re.fullmatch(r'(r\d+)\.([xyzw])', cmp[2])
    if not cond:
        return None
    temp, channel = cond.groups()
    for op in reversed(ops[:i]):
        if len(op) < 2:
            continue
        target, _, mask = op[1].partition('.')
        if target != temp or (mask and channel not in mask):
            continue
        if len(op) != 3 or op[0] != 'mov' or not re.fullmatch(r'c\d+', op[2]):
            return None
        defs = [d for d in ops[:i] if len(d) == 6 and d[:2] == ['def', op[2]]]
        if len(defs) == 1 and defs[0][2+'xyzw'.index(channel)] == '-1':
            return dict(input=reg, condition=cmp[2], literal=op[2]+'.'+channel, value=-1, selected='c6.x')
        return None


def compare(path, source, fxc, seen, tmp, registered, pool):
    name = path.stem
    model, version = MODELS[name.removeprefix('infected_')]
    dims = dimensions(STD/'fxctmp9'/(name+'.inc'))
    space = prod(v['maximum']+1 for v in dims.values())
    records = {}
    groups, aliases, info = decode_vcs(path.read_bytes(), dims, records)

    def retail(s, d):
        group = aliases.get(s, s)
        require(d in groups.get(group, ()), f'missing {name}[{s},{d}]')
        return signature(records[group][d], version)

    controls = {(0, 0)}
    for key, dim in dims.items():
        if dim['maximum']:
            fixed = dims['FLASHLIGHT']['weight'] if key in ('FLASHLIGHTSHADOWS', 'FLASHLIGHTDEPTHFILTERMODE') else 0
            weight = dim['weight']
            controls.add((fixed+weight, 0) if dim['kind'] == 'static' else (fixed, weight))
    if name == 'infected_ps30':
        # Cross detail with flashlight and eye glow, independent of trace coverage.
        base = dims['DETAILTEXTURE']['weight'] + dims['FLASHLIGHT']['weight']
        controls.update({(base, 0), (base+dims['EYEGLOW']['weight'], 0)})

    def check(pair):
        s, d = pair
        values = decode(dims, s, d)
        original = retail(s, d)
        data, warnings = compile_dx9(fxc, source, model, values, tmp/f'{name}-{s}-{d}.bin')
        rebuilt = signature(data, version)
        matches = {k: v is not None and v == rebuilt[k] for k, v in original.items()}
        canonical = aliases.get(s, s)
        result = dict(key=[s, d], submitted=(name, s, d) in seen, macros=values,
                      symbol=registered.get((name, s, d)), canonical_static=canonical,
                      matches=matches, warnings=warnings, retail=original, rebuilt=rebuilt)
        if not matches['declarations'] and values.get('EYEGLOW') and values.get('FLASHLIGHT'):
            blob = tmp/f'{name}-{s}-{d}-retail.bin'
            blob.write_bytes(records[canonical][d])
            asm = subprocess.check_output([fxc, '/nologo', '/dumpbin', blob])
            result['retail_eye_glow'] = eye_glow_selection(asm.decode('latin1'))
        return result

    pairs = controls | {(s, d) for n, s, d in seen.union(registered) if n == name}
    checks = list(pool.map(check, sorted(pairs)))
    # An additional high bit can change interfaces. Never project it onto a lower key.
    witnesses = {s: retail(s, 0) for s in range(space, info['total'], space)
                 if 0 in groups.get(aliases.get(s, s), ())}
    return dict(header=info, inc_total=space, checks=checks, higher_offsets=witnesses)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--vcs', type=Path, default=ROOT/'build/profiles/dev/windows/x64/release/game/hl2/shaders/fxc')
    parser.add_argument('--log', type=Path, action='append', default=[])
    parser.add_argument('--table', type=Path, help='also check every infected registration in this SM5 manifest')
    parser.add_argument('--out', type=Path, default=ROOT/'build/infected-audit.json')
    parser.add_argument('--strict', action='store_true')
    args = parser.parse_args()
    fxc, sources, seen = find_fxc(), source_map(), observed(args.log)
    table = args.table.read_bytes() if args.table else None
    registered = registered_keys(table.decode('ascii')) if table is not None else {}
    programs = {}
    args.out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='infected-', dir=args.out.parent.resolve()) as tmp, ThreadPoolExecutor(4) as pool:
        for suffix in MODELS:
            name = 'infected_'+suffix
            programs[name] = compare(args.vcs/(name+'.vcs'), sources[name], fxc, seen, Path(tmp), registered, pool)
    rows = [r for p in programs.values() for r in p['checks']]
    summary = {}
    for label, subset in [('total', rows), ('submitted', [r for r in rows if r['submitted']]),
                          ('registered', [r for r in rows if r['symbol']])]:
        summary[label] = dict(count=len(subset), **{k: sum(r['matches'][k] for r in subset)
                                                   for k in rows[0]['matches']})
    result = dict(fxc_sha256=sha256(fxc.read_bytes()).hexdigest(), summary=summary, programs=programs)
    if table is not None:
        result['table_sha256'] = sha256(table).hexdigest()
    args.out.write_text(json.dumps(result, indent=2)+'\n', encoding='utf8')
    print(json.dumps(summary))
    return int(args.strict and (any(not p['header']['same_layout_size'] for p in programs.values())
                                or any(not all(r['matches'].values()) for r in rows)))


if __name__ == '__main__':
    raise SystemExit(main())
