"""Translate the conservative PC SM2/3 subset and compile isolated SM5 candidates."""
import argparse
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


def build(spec, output, fxc, compiler_id, keys=None):
    parts = spec.lower().split(':')
    if len(parts) not in (1, 3):
        raise ValueError('use program[:static:dynamic]')
    name = parts[0]
    path = source_map().get(name)
    if not path or not path.is_file():
        raise ValueError('no source mapping')
    fixed, dynamic = map(int, parts[1:] or (0, 0))
    if keys is not None:
        index = keys.get(name, {})
        primary = index.get('aliases', {}).get(str(fixed), fixed)
        if dynamic not in index.get('groups', {}).get(str(primary), ()):
            raise ValueError('not a verified VCS key')
    values = decode(dimensions(STD/'fxctmp9'/(name+'.inc')), fixed, dynamic)
    deps, skips, issues = inputs(path, name.split('_')[-1])
    if issues:
        raise ValueError(str(issues))
    unresolved = []
    for skip in skips:
        result = substitute(parse_skip(skip, values), values)
        if not isinstance(result, int):
            unresolved.append(skip)
        elif result:
            raise ValueError('skipped combination: ' + skip)
    vertex = name.split('_')[-1].startswith('vs')
    source, bindings = translate(path.read_text('latin1'), vertex, values)
    profile = 'vs_5_0' if vertex else 'ps_5_0'
    flags = ['/nologo', '/WX', '/Ges', '/O3', '/T', profile, '/E', 'main']
    deps['source.hlsli'] = sha256((NATIVE/'source.hlsli').read_bytes()).hexdigest()
    fingerprint = sha256(json.dumps([source, compiler_id, flags, deps], sort_keys=True).encode()).hexdigest()
    hlsl = output/(fingerprint+'.hlsl')
    cached = output/(fingerprint+'.sha256')
    digest = cached.read_text().strip() if cached.exists() else ''
    blob = output/(digest+'.cso') if re.fullmatch('[0-9a-f]{64}', digest) else None
    if not hlsl.exists() or hlsl.read_text(encoding='utf8') != source:
        hlsl.write_text(source, encoding='utf8')
    if not blob or not blob.exists() or sha256(blob.read_bytes()).hexdigest() != digest:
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
            if not blob.exists() or blob.read_bytes() != data:
                binary.replace(blob)
            cached.write_text(digest)
    return dict(name=name, profile=profile, fixed=fixed, dynamic=dynamic, values=values,
                bindings=bindings, unresolved_skips=unresolved, dependencies=deps,
                candidate=hlsl.name, bytecode=blob.name)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('programs', nargs='*', default=DEMO)
    parser.add_argument('--out', type=Path, default=ROOT/'build/shader-candidates')
    parser.add_argument('--keys', type=Path, help='require keys generated by shader_audit.py --keys')
    args = parser.parse_args()
    keys = json.loads(args.keys.read_text(encoding='utf8')) if args.keys else None
    args.out.mkdir(parents=True, exist_ok=True)
    fxc = find_fxc()
    compiler = sha256(fxc.read_bytes()).hexdigest()
    candidates, errors = {}, {}
    for key in args.programs:
        try:
            candidates[key] = build(key, args.out, fxc, compiler, keys)
        except (ValueError, SyntaxError, FileNotFoundError) as exc:
            errors[key] = str(exc)
    manifest = dict(compiler=compiler, candidates=candidates, errors=errors)
    (args.out/'manifest.json').write_text(json.dumps(manifest, indent=2)+'\n', encoding='utf8')
    print(len(candidates), 'candidates,', len({r['bytecode'] for r in candidates.values()}), 'distinct DXBC')
    if errors:
        print(errors)
        raise SystemExit(1)
