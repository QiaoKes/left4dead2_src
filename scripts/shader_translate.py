"""Extract and compile missing retail VCS keys for isolated DX11 parity tests."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
import json
from pathlib import Path
import re
import struct
import subprocess

from shader_audit import ROOT, TABLE
from shader_vcs import decode_vcs, require
from shader_vcs_coverage import manifest


def extract(data, registered, stage, folder):
    version, total, stride = struct.unpack_from('<3I', data)
    require(version == 6 and 0 < stride <= total, 'expected PC v6')
    codes = {}
    groups, aliases, info = decode_vcs(data, {'id': dict(kind='dynamic', maximum=stride-1)}, codes)
    known = {codes[aliases.get(s, s)][d] for s, d in registered
             if d in codes.get(aliases.get(s, s), {})}
    samples = {}
    for fixed in sorted(groups.keys() | aliases.keys()):
        for dynamic, code in codes[aliases.get(fixed, fixed)].items():
            if (fixed, dynamic) in registered:
                continue
            require(len(code) >= 8 and not len(code) % 4 and code[2:4] ==
                    (b'\xfe\xff' if stage == 'vs' else b'\xff\xff') and
                    code[-4:] == b'\xff\xff\0\0', f'{folder}: bad DX9 stage or tokens')
            samples.setdefault(code, []).append([fixed, dynamic])
    if not samples:
        return
    folder.mkdir()
    index = {}
    for code, keys in samples.items():
        digest = sha256(code).hexdigest()
        (folder / (digest + '.bin')).write_bytes(code)
        index[digest] = dict(keys=keys, shared=code in known)
    (folder/'keys.json').write_text(json.dumps(index), encoding='ascii')
    return dict(stage=stage, sha256=info['sha256'], stride=stride, samples=len(index),
                missing=sum(map(len, samples.values())), new=len(samples.keys()-known),
                shared=sum(len(keys) for code, keys in samples.items() if code in known))


def inventory(root, table, out):
    data = table.read_bytes()
    registry = manifest(data)
    out.mkdir(parents=True, exist_ok=False)
    programs, skipped, seen = {}, {}, set()
    for path in sorted(root.rglob('*.vcs')):
        name = path.stem.lower()
        match = re.fullmatch(r'[a-z0-9_]+_(vs|ps)\d+b?', name)
        raw = path.read_bytes()
        if not match or raw[:4] != b'\x06\0\0\0':
            skipped[path.relative_to(root).as_posix()] = 'legacy or unsupported'
            continue
        stage = match[1]
        require(name not in seen, f'ambiguous VCS program {name}')
        seen.add(name)
        registered = registry.get((stage, name), set())
        row = extract(raw, registered, stage, out/name)
        if row:
            programs[name] = row
    require(programs, 'no missing PC v6 keys found')
    summary = {key: sum(p[key] for p in programs.values()) for key in ('missing', 'samples', 'shared', 'new')}
    result = dict(table_sha256=sha256(data).hexdigest(), summary=summary, programs=programs, skipped=skipped)
    (out/'inventory.json').write_text(json.dumps(result, indent=2), encoding='ascii')
    print(summary, 'skipped', len(skipped))
    return result


def compile_batch(out, result, compiler, jobs):
    # Only consume this run's newly created directories. Never import a previous
    # CSO, even when its DX9 digest is unchanged (binding rules may differ).
    def compile_one(name):
        folder = out/name
        run = subprocess.run([compiler, folder], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        (folder/'compile.log').write_bytes(run.stdout)
        keys = json.loads((folder/'keys.json').read_bytes())
        passed = {p.stem for p in folder.glob('*.cso')}
        require(passed <= keys.keys(), f'unexpected output for {name}')
        failures = sorted(keys.keys() - passed)
        require(run.returncode == int(bool(failures)), f'compiler aborted for {name}')
        return name, dict(compiled=len(passed), candidate_keys=sum(len(keys[d]['keys']) for d in passed),
                          failed=failures)

    with ThreadPoolExecutor(max_workers=jobs) as pool:
        reports = dict(pool.map(compile_one, result['programs']))
    summary = {key: sum(p[key] for p in reports.values()) for key in ('compiled', 'candidate_keys')}
    summary['failed'] = sum(len(p['failed']) for p in reports.values())
    report = dict(compiler_sha256=sha256(compiler.read_bytes()).hexdigest(), programs=reports, summary=summary)
    (out/'compile.json').write_text(json.dumps(report, indent=2), encoding='ascii')
    print(summary)
    return bool(summary['failed'] or result['skipped'])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--vcs', type=Path, default=ROOT/'build/profiles/dev/windows/x64/release/game/hl2/shaders')
    parser.add_argument('--table', type=Path, default=TABLE)
    parser.add_argument('--out', type=Path, default=ROOT/'build/vcs-batch')
    parser.add_argument('--compiler', type=Path, help='compile candidates and fail on any skipped or failed program')
    parser.add_argument('--jobs', type=int, default=6)
    args = parser.parse_args()
    result = inventory(args.vcs, args.table, args.out)
    if args.compiler:
        return int(compile_batch(args.out, result, args.compiler.resolve(), args.jobs))


if __name__ == '__main__':
    raise SystemExit(main())
