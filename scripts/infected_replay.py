"""Run original PC infected VCS against production SM5 with identical synthetic inputs."""
import argparse
from hashlib import sha256
import json
import os
from pathlib import Path
import subprocess

from shader_infected import ROOT, STD, dimensions, signature, decode_vcs, MODELS

BUILD = ROOT/'build/profiles/tests/windows/x64/release'
VERTICES = [(0, 0), (4, 0), (12, 0), (16, 0)]
PIXELS = [(0, 0), (60, 0), (240, 0), (720, 0), (30, 5), (7680, 0), (15360, 0), (15600, 0), (30780, 0)]


def extract(vcs, out):
    result = {}
    for stage, keys in [('vs30', VERTICES), ('ps30', PIXELS)]:
        name = 'infected_' + stage
        data = (vcs/(name+'.vcs')).read_bytes()
        records = {}
        _, aliases, _ = decode_vcs(data, dimensions(STD/'fxctmp9'/(name+'.inc')), records)
        result[name] = sha256(data).hexdigest()
        for fixed, dynamic in keys:
            code = records[aliases.get(fixed, fixed)][dynamic]
            signature(code, MODELS[stage][1])
            filename = f'{name}-{fixed}-{dynamic}.bin'
            (out/filename).write_bytes(code)
            result[filename] = sha256(code).hexdigest()
    return result


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--out', type=Path, required=True)
    cli.add_argument('--vcs', type=Path, default=ROOT/'build/profiles/dev/windows/x64/release/game/hl2/shaders/fxc')
    cli.add_argument('--runner', type=Path, default=BUILD/'render_tests.exe')
    cli.add_argument('--extract-only', action='store_true')
    args = cli.parse_args()
    out = args.out.resolve()
    out.mkdir(exist_ok=False, parents=True)
    hashes = extract(args.vcs, out)
    if args.extract_only:
        (out/'sources.json').write_text(json.dumps(hashes, indent=2))
        return
    hashes['runner'] = sha256(args.runner.read_bytes()).hexdigest()
    hashes['archive'] = sha256((args.runner.parent/'shaders/dx11_sm5.bin').read_bytes()).hexdigest()
    (out/'sources.json').write_text(json.dumps(hashes, indent=2))
    env = dict(os.environ, L4D2_INFECTED_REPLAY=str(out))
    env['PATH'] = str(ROOT/'src/lib/win64/bin') + os.pathsep + env['PATH']
    result = subprocess.run([args.runner, '--gtest_filter=NativeInfected.DISABLED_CompareRetail',
                             '--gtest_also_run_disabled_tests'], env=env)
    if not (out/'results.tsv').exists():
        raise SystemExit('missing infected test output')
    print((out/'results.tsv').read_text())
    raise SystemExit(result.returncode)


if __name__ == '__main__':
    main()
