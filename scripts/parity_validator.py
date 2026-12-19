"""Compare recorded state, typed attachments or replay selected inputs with current SM5."""
import argparse
import hashlib
import json
from pathlib import Path
import runpy
import struct
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
SCRIPTS = ROOT/'scripts'
BIN = ROOT/'build/profiles/tests/windows/x64/release'


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def select(fixtures, programs):
    selected = []
    for path in fixtures:
        spec = json.loads(path.read_text(encoding='utf8'))
        names = [spec[k][0] for k in ('vs', 'ps')]
        if not programs or any(n.startswith(p) for p in programs for n in names):
            selected.append(path)
    if not selected:
        raise ValueError('no matching input fixtures')
    return selected


def compare_images(pairs):
    compare = runpy.run_path(str(SCRIPTS/'render-diff.py'))['compare']
    return compare([x for x, _ in pairs], [y for _, y in pairs])


def validate(args):
    out = args.out.resolve()
    if not any([args.traces, args.color, args.depth, args.replay]):
        raise ValueError('select traces, attachments or replay')
    if args.program and not args.replay:
        raise ValueError('--program requires --replay')
    out.mkdir(parents=True)
    report = dict(errors=[], differences=[], replay=[])
    for kind in ('traces', 'color', 'depth'):
        paths = getattr(args, kind)
        if not paths:
            continue
        if kind == 'traces':
            compare = runpy.run_path(str(SCRIPTS/'compare-render-captures.py'))['compare']
            result = compare(*paths)
            result['sha256'] = [digest(p) for p in paths]
            different = bool(result['differences'])
        else:
            result = compare_images(paths)
            different = not result['identical']
        report[kind] = result
        if different:
            report['differences'].append(kind)
    if args.replay:
        exe = BIN/'render_tests.exe'
        archive = BIN/'shaders/dx11_sm5.bin'
        report['build'] = {p.name: digest(p) for p in [exe, archive]}
        for i, fixture in enumerate(select(args.replay, args.program)):
            output = out/f'replay-{i}'
            name = str(fixture)
            cmd = [sys.executable, '-B', str(SCRIPTS/'input_replay.py'),
                   '--fixture', str(fixture.resolve()), '--out', str(output)]
            with (out/f'replay-{i}.log').open('xb') as log:
                proc = subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT, timeout=120)
            row = dict(fixture=name, sha256=digest(fixture), exit=proc.returncode)
            report['replay'].append(row)
            if proc.returncode not in (0, 2) or not (output/'report.json').is_file():
                report['errors'].append(name)
                continue
            replay = json.loads((output/'report.json').read_text(encoding='utf8'))
            row.update(packet=replay['packetSHA256'], passes=len(replay['frames']), errors=replay['errors'])
            if proc.returncode or not replay['ok'] or not replay['frames']:
                report['differences'].append(name)
        if report['build'] != {p.name: digest(p) for p in [exe, archive]}:
            report['errors'].append('build changed during replay')
    report['ok'] = not report['errors'] and not report['differences']
    (out/'summary.json').write_text(json.dumps(report, indent=2, allow_nan=False), encoding='utf8')
    print('errors', report['errors'], 'differences', report['differences'], out/'summary.json')
    return 1 if report['errors'] else 0 if report['ok'] else 2


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', required=True, type=Path)
    parser.add_argument('--replay', nargs='+', type=Path)
    parser.add_argument('--program', action='append', default=[])
    parser.add_argument('--traces', nargs=2, type=Path)
    for field in ('color', 'depth'):
        parser.add_argument('--'+field, action='append', nargs=2, type=Path,
                            metavar=('REFERENCE', 'CANDIDATE'))
    try:
        sys.exit(validate(parser.parse_args()))
    except (OSError, ValueError, TypeError, IndexError, KeyError, struct.error, subprocess.SubprocessError) as exc:
        sys.exit(str(exc))
