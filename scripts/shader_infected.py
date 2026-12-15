"""Compare frozen infected DX9 parameters to PC v6 VCS without promoting any keys."""
import argparse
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


def compare(path, source, fxc, seen, tmp):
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
    checks = []
    for s, d in sorted(controls | {(s, d) for n, s, d in seen if n == name}):
        values = decode(dims, s, d)
        original = retail(s, d)
        data, warnings = compile_dx9(fxc, source, model, values, tmp/f'{name}-{s}-{d}.bin')
        rebuilt = signature(data, version)
        matches = {k: v is not None and v == rebuilt[k] for k, v in original.items()}
        checks.append(dict(key=[s, d], submitted=(name, s, d) in seen, macros=values,
                           matches=matches, warnings=warnings, retail=original, rebuilt=rebuilt))
    # An additional high bit can change interfaces. Never project it onto a lower key.
    witnesses = {s: retail(s, 0) for s in range(space, info['total'], space)
                 if 0 in groups.get(aliases.get(s, s), ())}
    return dict(header=info, inc_total=space, checks=checks, higher_offsets=witnesses)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--vcs', type=Path, default=ROOT/'build/windows/x64/release/game/hl2/shaders/fxc')
    parser.add_argument('--log', type=Path, action='append', default=[])
    parser.add_argument('--out', type=Path, default=ROOT/'build/infected-audit.json')
    parser.add_argument('--strict', action='store_true')
    args = parser.parse_args()
    fxc, sources, seen = find_fxc(), source_map(), observed(args.log)
    programs = {}
    args.out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='infected-', dir=args.out.parent.resolve()) as tmp:
        for suffix in MODELS:
            name = 'infected_'+suffix
            programs[name] = compare(args.vcs/(name+'.vcs'), sources[name], fxc, seen, Path(tmp))
    rows = [r for p in programs.values() for r in p['checks']]
    summary = {}
    for label, subset in [('total', rows), ('submitted', [r for r in rows if r['submitted']])]:
        summary[label] = dict(count=len(subset), **{k: sum(r['matches'][k] for r in subset)
                                                   for k in rows[0]['matches']})
    result = dict(fxc_sha256=sha256(fxc.read_bytes()).hexdigest(), summary=summary, programs=programs)
    args.out.write_text(json.dumps(result, indent=2)+'\n', encoding='utf8')
    print(json.dumps(summary))
    return int(args.strict and (any(not p['header']['same_layout_size'] for p in programs.values())
                                or any(not all(r['matches'].values()) for r in rows)))


if __name__ == '__main__':
    raise SystemExit(main())
