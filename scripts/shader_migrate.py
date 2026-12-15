"""Translate the conservative PC SM2/3 subset and compile isolated SM5 candidates."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from functools import lru_cache
from itertools import islice
from threading import Lock
from hashlib import sha256
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

from shader_audit import ROOT, STD, decode, dimensions, inputs, parse_skip, source_map, substitute

NATIVE = ROOT / 'src/materialsystem/shaderapidx11/sm5'
DEMO = ('clearalpha_ps20b', 'debugluxel_ps20b', 'rendertargetblit_ps20b',
        'rendertargetblit_vs20', 'floattoscreen_vanilla_ps20b', 'unlitgeneric_ps20b',
        'unlitgeneric_notexture_ps20b', 'copy_fp_rt_ps20b', 'bufferclearobeystencil_ps20b',
        'bufferclearobeystencil_vs20', 'bufferclearobeystencil_vs20:1:0',
        'filmgrain_ps20', 'filmdust_ps20')


def translate(text, vertex, values):
    """Reject unhandled headers, stages, samplers and macros rather than guess."""
    text = re.sub(r'//[^\n]*|/\*.*?\*/', '', text, flags=re.S)
    text = re.sub(r'^\s*#\s*include\s+"common_(?:ps|vs)_fxc\.h"\s*$', '', text, flags=re.M)
    text = re.sub(r'^\s*#define\s+HDRTYPE\s+HDR_TYPE_NONE\s*$', '', text, flags=re.M)
    for directive in re.findall(r'^\s*#\s*(.*)$', text, re.M):
        if directive.strip() in ('endif', 'else'):
            continue
        test = re.fullmatch(r'if\s*\(\s*(\w+)\s*==\s*\d+\s*\)\s*', directive)
        if not test or test[1] not in values:
            raise ValueError('unsupported preprocessor: ' + directive)
    text = re.sub(r'\bHALF([1-4]?)\b', r'float\1', text)
    # Only this specific FinalOutput path is identity in common_ps_fxc.h.
    text = re.sub(r'\bFinalOutput\(([^;]+?),\s*0,\s*PIXEL_FOG_TYPE_NONE,\s*TONEMAP_SCALE_NONE\s*\)',
                  r'(\1)', text)
    if re.search(r'\bFinalOutput\s*\(', text):
        raise ValueError('unmapped output transform')
    slots, resources = {}, {}

    def sampler(m):
        declared, name, index = m.groups()
        slot = int(index)
        if vertex or slot >= 16 or slot in slots:
            raise ValueError('unsupported sampler slot')
        uses = re.findall(r'\b(tex\w+)\s*\(\s*' + name + r'\s*,', text)
        kinds = {'tex2D': '2D', 'texCUBE': 'Cube', 'tex2Dgrad': '2D'}
        if not uses or any(k not in kinds for k in uses) or len({kinds[k] for k in uses}) != 1:
            raise ValueError('unsupported sampler usage')
        kind = kinds[uses[0]]
        if declared and declared.lower() != kind.lower():
            raise ValueError('sampler dimension mismatch')
        slots[slot] = name
        return (f'Texture{kind}<float4> tex_{name} : register(t{slot});\n'
                f'SamplerState samp_{name} : register(s{slot});')

    def constant(m):
        width, name, number = m.groups()
        slot = int(number)
        if slot >= 256 or slot in resources:
            raise ValueError('invalid constant slot')
        resources[slot] = name
        return f'\n#define {name} (c[{slot}].{"xyzw"[:int(width or 1)]})\n'

    text = re.sub(r'\bsampler(2D|CUBE)?\s+(\w+)\s*:\s*register\(\s*s(\d+)\s*\)\s*;',
                  sampler, text)
    for name in slots.values():
        for old, new in [('tex2D', 'Sample'), ('texCUBE', 'Sample'), ('tex2Dgrad', 'SampleGrad')]:
            text = re.sub(r'\b' + old + r'\s*\(\s*' + name + r'\s*,', f'tex_{name}.{new}(samp_{name},', text)
    text = re.sub(r'\b(?:const\s+)?float([1-4]?)\s+(\w+)\s*:\s*register\(\s*c(\d+)\s*\)\s*;', constant, text)
    if re.search(r'\b(?:sampler\w*|tex2D\w*|texCUBE\w*)\b|register\s*\(\s*[cib]', text):
        raise ValueError('unmapped resource')
    header = '#define VERTEX_STAGE 1\n' if vertex else ''
    header += (NATIVE/'source.hlsli').read_text(encoding='utf8') + '\n'
    header += ''.join(f'#define {k} {v}\n' for k, v in sorted(values.items()))
    if vertex:
        output = re.search(r'struct\s+VS_OUTPUT\s*\{([^}]+)\}', text)
        pos = output and re.search(r'float4\s+(\w+)\s*:\s*POSITION0?\s*;', output[1])
        if not pos or not re.search(r'VS_OUTPUT\s+main\s*\(\s*(?:const\s+)?VS_INPUT\s+\w+\s*\)', text):
            raise ValueError('unsupported vertex signature')
        fields = re.sub(r':\s*POSITION0?\b', ': SV_Position', output[1])
        text = text[:output.start(1)] + fields + text[output.end(1):]
        text = re.sub(r'\bmain\s*\(', 'OriginalVS(', text)
        text += f'''
VS_OUTPUT main(VS_INPUT v, out float4 clip0 : SV_ClipDistance0, out float2 clip1 : SV_ClipDistance1)
{{
    VS_OUTPUT result = OriginalVS(v);
    Varyings raster = (Varyings)0;
    SetPosition(raster, result.{pos[1]}, 0);
    result.{pos[1]} = raster.position;
    clip0 = raster.clip0;
    clip1 = raster.clip1;
    return result;
}}
'''
    else:
        signature = re.search(r'\bfloat4\s+main\s*\(\s*((?:const\s+)?PS_INPUT\s+\w+)?\s*\)\s*:\s*COLOR0?\b', text)
        if not signature or re.search(r':\s*(?:POSITION|VPOS|VFACE|DEPTH)\b', text):
            raise ValueError('unsupported pixel signature')
        arg = signature[1] or ''
        text = text[:signature.start()] + f'float4 OriginalPS({arg})' + text[signature.end():]
        text += f'''
float4 main({"PS_INPUT v" if arg else ""}) : SV_Target0
{{
    float4 result = OriginalPS({"v" if arg else ""});
    TestAlpha(result.a);
    return result;
}}
'''
    return header + text, dict(samplers=slots, constants=resources)


def find_fxc():
    if shutil.which('fxc.exe'):
        return Path(shutil.which('fxc.exe'))
    kits = Path(os.environ.get('ProgramFiles(x86)', 'C:/Program Files (x86)'))/'Windows Kits/10/bin'
    candidates = sorted(kits.glob('*/x64/fxc.exe'))
    if not candidates:
        raise FileNotFoundError('Windows SDK fxc.exe not found')
    return candidates[-1]


def metadata(name, sources):
    path = sources.get(name)
    if not path or not path.is_file():
        raise ValueError('no source mapping')
    deps, skips, issues = inputs(path, name.split('_')[-1])
    if issues:
        raise ValueError(str(issues))
    deps['source.hlsli'] = sha256((NATIVE/'source.hlsli').read_bytes()).hexdigest()
    return path.read_text('latin1'), dimensions(STD/'fxctmp9'/(name+'.inc')), deps, skips


# Different keys can lower to exactly the same source and/or binary.
# Serialize access to those cache entries only.
SOURCE_LOCKS = [Lock() for _ in range(64)]
BLOB_LOCK = Lock()


def build(spec, output, fxc, compiler_id, keys=None, lookup=None):
    parts = spec.lower().split(':')
    if len(parts) not in (1, 3):
        raise ValueError('use program[:static:dynamic]')
    name = parts[0]
    fixed, dynamic = map(int, parts[1:] or (0, 0))
    if keys is not None:
        index = keys.get(name, {})
        primary = index.get('aliases', {}).get(str(fixed), fixed)
        if dynamic not in index.get('groups', {}).get(str(primary), ()):
            raise ValueError('not a verified VCS key')
    text, dims, deps, skips = lookup(name) if lookup else metadata(name, source_map())
    values = decode(dims, fixed, dynamic)
    unresolved = []
    for skip in skips:
        result = substitute(parse_skip(skip, values), values)
        if not isinstance(result, int):
            unresolved.append(skip)
        elif result:
            raise ValueError('skipped combination: ' + skip)
    vertex = name.split('_')[-1].startswith('vs')
    source, bindings = translate(text, vertex, values)
    profile = 'vs_5_0' if vertex else 'ps_5_0'
    flags = ['/nologo', '/WX', '/Ges', '/O3', '/T', profile, '/E', 'main']
    fingerprint = sha256(json.dumps([source, compiler_id, flags, deps], sort_keys=True).encode()).hexdigest()
    with SOURCE_LOCKS[int(fingerprint[:2], 16) % len(SOURCE_LOCKS)]:
        blob, hit = compile_cached(output, fingerprint, source, fxc, flags)
    return dict(name=name, profile=profile, fixed=fixed, dynamic=dynamic, values=values,
                bindings=bindings, unresolved_skips=unresolved, dependencies=deps,
                candidate=fingerprint+'.hlsl', bytecode=blob.name, cache_hit=hit)


def compile_cached(output, fingerprint, source, fxc, flags):
    hlsl = output/(fingerprint+'.hlsl')
    cached = output/(fingerprint+'.sha256')
    digest = cached.read_text().strip() if cached.exists() else ''
    blob = output/(digest+'.cso') if re.fullmatch('[0-9a-f]{64}', digest) else None
    if not hlsl.exists() or hlsl.read_text(encoding='utf8') != source:
        hlsl.write_text(source, encoding='utf8')
    with BLOB_LOCK:
        hit = bool(blob and blob.is_file() and sha256(blob.read_bytes()).hexdigest() == digest)
    if not hit:
        with tempfile.TemporaryDirectory(dir=output) as tmp:
            binary = Path(tmp)/'program.cso'
            result = subprocess.run([fxc, *flags, '/Fo', binary, hlsl],
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            if result.returncode:
                raise ValueError(result.stdout.decode(errors='replace')[:1500])
            data = binary.read_bytes()
            if not data.startswith(b'DXBC'):
                raise ValueError('invalid bytecode')
            digest = sha256(data).hexdigest()
            blob = output/(digest+'.cso')
            with BLOB_LOCK:
                if not blob.exists() or blob.read_bytes() != data:
                    binary.replace(blob)
            cached.write_text(digest)
    return blob, hit


def family(name):
    return re.sub(r'_(?:vs|ps)\d+[a-z]?$', '', name.partition(':')[0].lower())


def select(programs, batches, filters):
    wanted = {item.lower() for item in filters}
    chosen = {}
    seen = 0

    def add(entry):
        nonlocal seen
        if isinstance(entry, list) and len(entry) == 3:
            if not isinstance(entry[0], str) or any(type(i) is not int for i in entry[1:]):
                raise ValueError('invalid shader key')
            entry = ':'.join(map(str, entry))
        if not isinstance(entry, str) or not re.fullmatch(r'[a-zA-Z0-9_]+(?::\d+:\d+)?', entry):
            raise ValueError(f'invalid shader key {str(entry)[:96]}')
        seen += 1
        if wanted and family(entry) not in wanted:
            return
        pieces = entry.lower().split(':')
        chosen.setdefault((pieces[0], *map(int, pieces[1:] or (0, 0))), entry.lower())

    for spec in programs or (() if batches else DEMO):
        add(spec)
    for path in batches:
        with path.open(encoding='utf-8-sig') as stream:
            if path.suffix.lower() == '.txt':
                for line in stream:
                    if line.strip():
                        add(line.strip())
                continue
            data = json.load(stream)
            if isinstance(data, dict):
                data = data.get('missing')
            if not isinstance(data, list):
                raise ValueError(f'{path}: expected JSON key list or audit missing array')
            for item in data:
                add(item)
    if seen and not chosen:
        raise ValueError('no matching shader family')
    return list(chosen.values())


def batch(programs, output, fxc, compiler, keys, jobs):
    sources = source_map()

    @lru_cache(None)
    def lookup(name):
        return metadata(name, sources)

    def run(spec):
        try:
            return spec, build(spec, output, fxc, compiler, keys, lookup), None
        except (ValueError, SyntaxError, OSError, ArithmeticError) as exc:
            return spec, None, str(exc)

    candidates, errors, families = {}, {}, {}
    with ThreadPoolExecutor(max_workers=jobs) as pool:
        pending = iter(programs)
        while chunk := list(islice(pending, jobs*4)):
            for spec, result, error in pool.map(run, chunk):
                stats = families.setdefault(family(spec), dict(cached=0, compiled=0, failed=0))
                if error is not None:
                    errors[spec] = error
                    stats['failed'] += 1
                else:
                    candidates[spec] = result
                    stats['cached' if result['cache_hit'] else 'compiled'] += 1
    summary = dict(selected=len(programs), failed=len(errors),
                   cached=sum(s['cached'] for s in families.values()),
                   compiled=sum(s['compiled'] for s in families.values()),
                   distinct_dxbc=len({r['bytecode'] for r in candidates.values()}))
    return dict(compiler=compiler, candidates=candidates, errors=errors, families=families, summary=summary)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('programs', nargs='*')
    parser.add_argument('--out', type=Path, default=ROOT/'build/shader-candidates')
    parser.add_argument('--keys', type=Path, help='require keys generated by shader_audit.py --keys')
    parser.add_argument('--batch', type=Path, action='append', default=[],
                        help='audit JSON missing, JSON key array, or combo analyzer candidates.txt')
    parser.add_argument('--family', action='append', default=[], help='exact program stem without stage')
    parser.add_argument('--jobs', type=int, default=min(8, os.cpu_count() or 1))
    args = parser.parse_args()
    if not 1 <= args.jobs <= 64:
        parser.error('jobs must be 1..64')
    manifest = args.out/'manifest.json'
    if any(p and p.resolve() == manifest.resolve() for p in [args.keys, *args.batch]):
        parser.error('manifest and input must be distinct')
    programs = select(args.programs, args.batch, args.family)
    keys = json.loads(args.keys.read_text(encoding='utf-8-sig')) if args.keys else None
    if args.keys and not isinstance(keys, dict):
        raise ValueError('invalid VCS catalog')
    args.out.mkdir(parents=True, exist_ok=True)
    fxc = find_fxc() if programs else None
    compiler = sha256(fxc.read_bytes()).hexdigest() if fxc else None
    result = batch(programs, args.out, fxc, compiler, keys, args.jobs)
    with tempfile.TemporaryDirectory(dir=args.out) as tmp:
        draft = Path(tmp)/'manifest.json'
        draft.write_text(json.dumps(result, indent=2)+'\n', encoding='utf8')
        draft.replace(manifest)
    print(result['summary'], manifest)
    if result['errors']:
        raise SystemExit(1)


if __name__ == '__main__':
    try:
        main()
    except (OSError, TypeError, ValueError, AttributeError) as exc:
        raise SystemExit(str(exc))
