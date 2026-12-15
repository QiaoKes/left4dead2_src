"""Run production PC combo assignments on bounded offline material fixtures."""
import argparse
from collections import Counter
import itertools
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile

from shader_audit import ROOT, STD, TABLE
from shader_pack import ROW
from shader_scan import GAME, ORDER, canonical, archive, unpack
import material_effects
import material_passes

BUILD = ROOT / 'build'
PROGRAMS = {
    'black': ('black.cpp', 'black_vs20', 'black_ps20b'),
    'splinerope': ('splinerope.cpp', 'splinerope_vs20', 'splinerope_ps20b'),
    'shadow': ('shadow.cpp', 'shadow_vs20', 'shadow_ps20b'),
    'unlittwotexture': ('unlittwotexture_dx9.cpp', 'unlittwotexture_vs20', 'unlittwotexture_ps20b'),
    'sky': ('sky_hdr_dx9.cpp', 'sky_vs20', 'sky_ps20b'),
    'sky_rgbs': ('sky_hdr_dx9.cpp', 'sky_vs20', 'sky_hdr_compressed_rgbs_ps20b'),
    'decalmodulate': ('decalmodulate_dx9.cpp', 'decalmodulate_vs30', 'decalmodulate_ps30'),
    'shatteredglass': ('shatteredglass.cpp', 'shatteredglass_vs20', 'shatteredglass_ps20b'),
    'generic': ('vertexlitgeneric_dx9_helper.cpp', 'vertexlit_and_unlit_generic_vs30',
                'vertexlit_and_unlit_generic_ps30'),
    'bump': ('vertexlitgeneric_dx9_helper.cpp', 'vertexlit_and_unlit_generic_bump_vs30',
             'vertexlit_and_unlit_generic_bump_ps30'),
    'world': ('lightmappedgeneric_dx9_helper.cpp', 'lightmappedgeneric_vs20', 'lightmappedgeneric_ps20b'),
    'infected': ('infected.cpp', 'infected_vs30', 'infected_ps30'),
    'windowimposter': ('windowimposter_dx90.cpp', 'windowimposter_vs20', 'windowimposter_ps20b'),
}
FAMILIES = dict(lightmappedgeneric='world', worldvertextransition='world',
                black='black', splinerope='splinerope', shadow='shadow', unlittwotexture='unlittwotexture',
                sky='sky', decalmodulate='decalmodulate', shatteredglass='shatteredglass',
                vertexlitgeneric='generic', unlitgeneric='generic',
                infected='infected', windowimposter='windowimposter')
FIELDS = {
    'black': ['numBones'],
    'splinerope': ['bShadowDepth'],
    'shadow': ['bBlobbyShadows', 'bDeferredShadows'],
    'unlittwotexture': ['bTranslucent', 'vertexCompression', 'numBones'],
    'sky': [],
    'sky_rgbs': [],
    'decalmodulate': ['bHasVertexAlpha', 'vertexCompression', 'numBones'],
    'shatteredglass': ['bHasEnvmap', 'bHasEnvmapMask', 'bHasVertexColor', 'bHasBaseAlphaEnvmapMask', 'hdr'],
    'world': """hasBump hasSSBump hasBaseTexture2 hasLightWarpTexture hasBump2 hasDetailTexture
    hasSelfIllum bumpMask bHasBlendModulateTexture hasNormalMapAlphaEnvmapMask
    hasEnvmapMask hasDiffuseBumpmap hasEnvmap bSeamlessMapping bHasOutline bHasSoftEdges
    hasBaseAlphaEnvmapMask bMaskedBlending bBlendTintByBaseAlpha MATERIAL_VAR_VERTEXCOLOR
    baseNoEnv secondNoEnv nDetailBlendMode bVertexShaderFastPath bPixelShaderFastPath
    envmapContrast bWriteWaterFogToAlpha""".split(),
    'infected': """bDepthOnly bHasFlashlight bHasDetailTexture bWounded bBurning bEyeGlow
    bHalfLambert bIsTranslucent nShadowFilterMode numBones staticLight lights bFlashlightShadows""".split(),
    'windowimposter': [],
}
ADAPTER = {
    'black': """
    struct API { int bones; int GetCurrentNumBones() const { return bones; } } api{numBones};
    auto s_pShaderAPI = &api;
    """,
    'splinerope': 'bool bShaderSrgbRead = false;',
    'shadow': '',
    'unlittwotexture': 'int nLightingPreviewMode = 0; bool bWorldNormal = false;',
    'sky': '',
    'sky_rgbs': '',
    'decalmodulate': """
    int nLightingPreviewMode = 0;
    struct API { int bones; int GetCurrentNumBones() const { return bones; } } api{numBones};
    auto pShaderAPI = &api;
    """,
    'shatteredglass': """
    struct Config { int hdr; int GetHDRType() const { return hdr; } } config{hdr};
    auto g_pHardwareConfig = &config;
    """,
    'world': """
    struct { int m_nEnvmap=0, m_nBaseTextureNoEnvmap=1, m_nBaseTexture2NoEnvmap=2; } info;
    IMaterialVar env{hasEnvmap}, first{baseNoEnv}, second{secondNoEnv};
    IMaterialVar *params[] = {&env,&first,&second};
    struct Context { int m_bPixelShaderForceFastPathBecauseOutline; } context{bHasOutline};
    auto pContextData = &context;
    bool hasBumpMask = hasBump && hasBump2 && bumpMask && !hasSelfIllum &&
                       !hasDetailTexture && !hasBaseTexture2 && !baseNoEnv;
    int bumpmap_variant = hasSSBump ? 2 : hasBump;
    int nLightingPreviewMode=0, nNormalDecodeMode=0, nNormalMaskDecodeMode=0;
    bool bParallaxMapping=false, bShaderSrgbRead=false, bFlashlightShadows=false;
    """,
    'infected': """
    struct { int m_bStaticLight, m_nNumLights; } lightState{staticLight, lights};
    bool bWorldNormal=false;
    int vertexCompression=0;
    """,
    'windowimposter': '',
}


FIELDS['generic'] = FIELDS['bump'] = """hasDiffuseLighting bHasVertexAlpha bHasVertexColor
bHasEnvmap bHalfLambert bHasFlashlight bSeamlessBase bSeamlessDetail separate bIsDecal
nTreeSwayMode hasSelfIllumInEnvMapMask bHasDetailTexture bHasEnvmapMask hasBaseAlphaEnvmapMask
bHasEnvMapFresnel bHasSelfIllum nDetailBlendMode bBlendTintByBaseAlpha bHasDiffuseWarp
bHasSelfIllumFresnel hasNormalMapAlphaEnvmapMask numBones vertexCompression stat lights
bWriteWaterFogToAlpha bFlashlightShadows""".split()
ADAPTER['generic'] = ADAPTER['bump'] = """
    struct { int m_nSeparateDetailUVs; } info{separate};
    IMaterialVar **params = nullptr;
    auto IsBoolSet = [](int value, IMaterialVar **) { return value != 0; };
    struct Light {
        int m_bStaticLight, m_nNumLights, m_bAmbientLight;
        bool HasDynamicLight() const { return m_nNumLights || m_bAmbientLight; }
    } lightState{stat, lights, lights != 0};
    int nLightingPreviewMode=0, nShadowFilterMode=0, nTessellationMode=0;
    bool bHasHeightFog=false, bShaderSrgbRead=false, bStaticLight3Streams=false;
    bool bWorldNormal=false, bHasFlashlightOnly=bHasFlashlight, bUberlight=false;
    auto ToolsEnabled = []() { return false; };
"""


for module in (material_passes, material_effects):
    PROGRAMS.update(module.PROGRAMS)
    FIELDS.update(module.FIELDS)
    ADAPTER.update(module.ADAPTER)
FAMILIES.update({family: family for family in material_passes.PROGRAMS})
FAMILIES.update(material_effects.FAMILIES)
FAMILIES['wireframe'] = 'generic'


def selector(source, program, stage, kind):
    tag = f'{kind}_{stage}_SHADER'
    pattern = (rf'DECLARE_{tag}\(\s*{program}\s*\);.*?'
               rf'(?=SET_{tag}(?:_CMD)?\(\s*(?:\w+\s*,\s*)?{program}\s*\);)')
    matches = re.findall(pattern, source, re.S)
    if len({' '.join(m.split()) for m in matches}) != 1:
        raise ValueError(f'ambiguous or missing selector {program} {tag}')
    return matches[0]


def compile_executor(work):
    classes, cases = {}, []
    for number, (family, (filename, vs, ps)) in enumerate(PROGRAMS.items()):
        source = re.sub(r'//[^\n]*|/\*.*?\*/', '', (STD / filename).read_text('latin1'), flags=re.S)
        fields = FIELDS[family]
        cases.append(f'case {number}: {{')
        if fields:
            cases.append('int ' + ', '.join(fields) + ';')
        cases.append('if (!(std::cin >> ' + ' >> '.join(['MATERIAL_VAR_VERTEXFOG', *fields]) + ')) return 3;')
        cases.append(ADAPTER[family])
        for stage, program in [('VERTEX', vs), ('PIXEL', ps)]:
            if program not in classes:
                inc = (STD / 'fxctmp9' / (program + '.inc')).read_text('latin1')
                classes[program] = inc[inc.index(f'class {program}_Static_Index'):
                                       inc.index(f'#define shaderDynamicTest_{program}')]
            for kind in ('STATIC', 'DYNAMIC'):
                # These PC passes have no dynamic dimension. The blur helpers
                # even declare a PS20 index as VS, also a constant zero.
                if program in ('downsample_vs20', 'hdrselectrange_vs20'):
                    # Direct SetVertexShader(name, 0) followed by SetVertexShaderIndex(0).
                    if classes[program].count('return 0;') != 2:
                        raise ValueError('nonconstant index: ' + program)
                    cases.append(f'DECLARE_{kind}_VERTEX_SHADER({program});')
                elif kind == 'DYNAMIC' and program in (
                        'blurfilter_vs20', 'hsv_ps20b', 'filmdust_ps20', 'filmgrain_ps20'):
                    if 'return 0;' not in classes[program].split('class ' + program + '_Dynamic_Index')[1]:
                        raise ValueError('nonconstant index: ' + program)
                    cases.append(f'DECLARE_DYNAMIC_{stage}_SHADER({program});')
                else:
                    cases.append(selector(source, program, stage, kind))
        cases.append("""int keys[] = {vs.GetIndex(), vd.GetIndex(), ps.GetIndex(), pd.GetIndex()};
        for (int key : keys) std::cout << key << ' ';
        std::cout << '\\n';
        break;
        }""")
    (work / 'indices.inc').write_text('\n'.join(classes.values()), 'latin1')
    (work / 'selectors.inc').write_text('\n'.join(cases), 'latin1')
    finder = Path(os.environ['ProgramFiles(x86)']) / 'Microsoft Visual Studio/Installer/vswhere.exe'
    vs = subprocess.check_output([finder, '-latest', '-products', '*', '-requires',
                                  'Microsoft.VisualStudio.Component.VC.Tools.x86.x64',
                                  '-property', 'installationPath', '-utf8'], encoding='utf8').strip()
    vcvars = Path(vs) / 'VC/Auxiliary/Build/vcvars64.bat'
    (work / 'material_exec.cpp').write_bytes(Path(__file__).with_suffix('.cpp').read_bytes())
    subprocess.run(f'call "{vcvars}" >nul && cl /nologo /EHsc /std:c++latest /O2 material_exec.cpp',
                   shell=True, cwd=work, check=True)
    return work / 'material_exec.exe'


def texture_name(name):
    return canonical(name).removeprefix('materials/').removesuffix('.vtf')


def texture_flags(game, inventory):
    targets = set()
    for items in [inventory['materials'], *(m['overrides'] for m in inventory['maps'].values())]:
        for material in items.values():
            params = material['params']
            if material['shader'] in FAMILIES:
                if params.get('$detail') and FAMILIES[material['shader']] == 'world':
                    targets.add(texture_name(params['$detail']))
                if params.get('$basealphaenvmapmask') and params.get('$basetexture'):
                    targets.add(texture_name(params['$basetexture']))
    flags = {}
    for mount in ORDER:
        root = game / mount
        entries = {canonical(path.relative_to(root).as_posix()): path
                   for path in (root / 'materials').rglob('*.vtf')}
        for pak in sorted(root.glob('pak*_dir.vpk')):
            for path, entry in archive(pak):
                if path.endswith('.vtf'):
                    entries.setdefault(path, entry)
        for name in targets - flags.keys():
            entry = entries.get('materials/' + name + '.vtf')
            if entry:
                data = entry.read_bytes() if isinstance(entry, Path) else unpack(entry)
                if len(data) < 24 or data[:4] != b'VTF\0':
                    raise ValueError('invalid VTF: ' + name)
                flags[name] = int.from_bytes(data[20:24], 'little')
    return flags, sorted(targets - flags.keys())


def fixtures(family, params, shader='', flags=None):
    def number(key, default=0):
        value = str(params.get('$' + key, default))
        match = re.match(r'\s*([+-]?(?:\d+\.?\d*|\.\d+))', value)
        return float(match[1]) if match else default

    def flag(key):
        return number(key) != 0

    def texture(key):
        return bool(params.get('$' + key))

    fog = flag('vertexfog')
    flags = flags or {}
    base_alpha = flag('basealphaenvmapmask') and bool(
        flags.get(texture_name(params.get('$basetexture', '')), 0x3000) & 0x3000)
    fog_modes = (fog,) if '$vertexfog' in params else (False, True)
    if family in material_passes.PROGRAMS:
        yield from material_passes.fixtures(family, fog, number, flag, texture)
    elif family in ('generic', 'bump'):
        lit = shader == 'vertexlitgeneric'
        detail = texture('detail')
        opaque = not any(flag(k) for k in ('translucent', 'alphatest', 'additive'))
        states = [(0, 0, 0, 0, 0)]
        if lit:
            states = [(bones, 1, stat, lights, 0)
                      for bones, stat in [(0, 0), (0, 1), (1, 0)]
                      for lights in (range(5) if family == 'bump' else range(2))]
            states.extend((bones, 1, 0, 0, flash) for bones in (0, 1) for flash in (1, 2))
        for fog, (bones, compressed, stat, lights, flash) in itertools.product(fog_modes, states):
            env = not flash and texture('envmap')
            illum = not flash and flag('selfillum')
            mask = env and texture('envmapmask')
            for water in range(1 + (opaque and not flash)):
                yield (fog, lit, not lit and flag('vertexalpha'), not lit and flag('vertexcolor'),
                       env, flag('halflambert'), bool(flash), flag('seamless_base'), flag('seamless_detail'),
                       flag('separatedetailuvs'), flag('decal'), int(number('treesway')),
                       mask and flag('selfillum_envmapmask_alpha'), detail, mask, base_alpha,
                       flag('envmapfresnel'), illum, int(number('detailblendmode')) if detail else 0,
                       not detail and flag('blendtintbybasealpha'), lit and not flash and texture('lightwarptexture'),
                       illum and not detail and flag('selfillumfresnel'), flag('normalmapalphaenvmapmask'),
                       bones, compressed, stat, lights, water, flash == 2)
    elif family in ('windowimposter', 'sky', 'sky_rgbs'):
        yield (fog,)
    elif family == 'black':
        for bones in (0, 1):
            yield (fog, bones)
    elif family == 'splinerope':
        yield (fog, flag('shadowdepth'))
    elif family == 'shadow':
        yield (fog, flag('blobbyshadows'), flag('deferredshadows'))
    elif family == 'unlittwotexture':
        # Render-target alpha and modulation can vary independently of the VMT.
        modes = (1,) if flag('translucent') or number('alpha', 1) < 1 else (0, 1)
        for alpha, compression, bones in itertools.product(modes, (0, 1), (0, 1)):
            yield (fog, alpha, compression, bones)
    elif family == 'decalmodulate':
        for compression, bones in itertools.product((0, 1), repeat=2):
            yield (fog, flag('vertexcolor') and flag('vertexalpha'), compression, bones)
    elif family == 'shatteredglass':
        env = texture('envmap')
        for hdr in range(3):
            yield (fog, env, env and texture('envmapmask'), flag('vertexcolor'),
                   texture('basetexture') and base_alpha, hdr)
    elif family == 'infected':
        # Changing runtime proxies and the active pass changes the snapshot.
        passes = [(0, 0, 0, n) for n in range(5)] + [(1, 0, 0, 0), (0, 1, 0, 0), (0, 1, 1, 0)]
        for (depth, flash, shadows, lights), wounded, burning, bones in itertools.product(
                passes, (0, 1), (0, 1), (0, 1)):
            yield (fog, depth, flash, texture('detail'), wounded, burning, flag('eyeglow'),
                   flag('halflambert'), number('alpha', 1) < 1, 0, bones, 0, lights, shadows)
    else:
        base2 = texture('basetexture') and texture('basetexture2')
        transforms = any(texture(k) for k in ('basetexturetransform', 'bumptransform',
                                              'bumptransform2', 'envmapmasktransform'))
        contrast = number('envmapcontrast')
        tint = re.findall(r'[+-]?[.\d]+', str(params.get('$selfillumtint', '')))
        tinted = flag('selfillum') and any(x not in ('1', '1.0', '1.00') for x in tint)
        opaque = not any(flag(x) for x in ('translucent', 'alphatest', 'additive'))
        for fog, quality, water in itertools.product(fog_modes, (0, 1), range(1 + opaque)):
            bump = quality and texture('bumpmap')
            detail = quality and texture('detail')
            mode = int(number('detailblendmode')) if detail else 12
            if detail and flags.get(texture_name(params['$detail']), 0) & 0x08000000:
                mode = 10 if bump else 11
            env = quality and texture('envmap') and params['$envmap'].lower() != 'env_cubemap'
            fast = not tinted and (not env or (contrast in (0, 1) and number('envmapsaturation', 1) == 1
                                               and number('fresnelreflection', 1) == 1))
            yield (fog, bump, bump and flag('ssbump'), base2, texture('lightwarptexture'),
                   bump and texture('bumpmap2'), detail, flag('selfillum'), texture('bumpmask'),
                   texture('blendmodulatetexture'), quality and flag('normalmapalphaenvmapmask'),
                   env and texture('envmapmask') and not texture('bumpmap'),
                   bump and not flag('nodiffusebumplighting'), env,
                   flag('seamless_scale'), flag('outline'), flag('softedges'), base_alpha,
                   flag('maskedblending'), flag('blendtintbybasealpha'), flag('vertexcolor'),
                   flag('basetexturenoenvmap'), flag('basetexture2noenvmap'),
                   mode, not transforms and not detail,
                   fast, contrast == 1, water)


def profiles(inventory, flags, *, direct=None, fallback=None, origins=None, incompatible=None):
    inputs, counts, excluded = {}, Counter(), Counter()
    sources = [('', inventory['materials'])]
    sources.extend((name + ':', m['overrides']) for name, m in inventory['maps'].items())
    for prefix, materials in sources:
        for path, material in materials.items():
            label = shader = material['shader']
            visited = {path}
            while shader == 'subrect':
                target = canonical(material['params'].get('$material', '')).removeprefix('materials/').removesuffix('.vmt')
                if target in visited:
                    shader = 'subrect/cycle'
                    break
                visited.add(target)
                material = materials.get(target, inventory['materials'].get(target))
                if not material:
                    shader = 'subrect/missing'
                    break
                shader = material['shader']
            if shader in material_passes.DIRECT:
                keys = material_passes.direct_keys(shader, material['params'])
                if (keys and keys[0][0] == 'screenspaceeffect_vs20' and keys[1][0] == 'lpreview1_ps20b'
                        and incompatible is not None):
                    # No custom VS supplied. The default VS cannot supply the
                    # projector attributes consumed by lpreview1_ps2x.fxc.
                    incompatible[prefix + path] = dict(keys=keys, reason='missing TEXCOORD2..5')
                    counts[label + '/invalid-interface'] += 1
                elif direct is None or keys is None:
                    excluded[shader + '/direct'] += 1
                else:
                    direct.setdefault(keys, dict(material=prefix + path, family=shader, inputs=material['params']))
                    counts[label] += 1
                continue
            if shader in material_passes.UNREGISTERED and fallback is not None:
                fallback[prefix + path] = shader
                label += '/wireframe'
                shader = 'wireframe'
                material = dict(params={})
            if shader not in FAMILIES:
                excluded[shader] += 1
                continue
            family = FAMILIES[shader]
            params = material['params']
            if family == 'sky' and params.get('$hdrcompressedtexture'):
                family = 'sky_rgbs'
            if family == 'generic':
                if params.get('$bumpmap') or params.get('$lightwarptexture'):
                    family = 'bump'
                if params.get('$phong', '0') not in ('0', '0.0'):
                    label += '/mat_phong=0'
            if shader in material_effects.FAMILIES:
                rows = material_effects.routes(shader, params, flags)
            else:
                rows = ((family, profile) for profile in fixtures(family, params, shader, flags))
            routed = False
            for family, profile in rows:
                routed = True
                if len(profile) != len(FIELDS[family]) + 1:
                    raise ValueError('wrong input count for ' + family)
                key = (family, tuple(map(int, profile)))
                inputs.setdefault(key, prefix + path)
                if origins is not None:
                    origins.setdefault(key, set()).add(prefix + path)
            if routed:
                counts[label] += 1
            else:
                excluded[label + '/no-pass'] += 1
    return inputs, counts, excluded


def execute(exe, inputs, origins=None):
    lines = [' '.join(map(str, [list(PROGRAMS).index(family), *values])) for family, values in inputs]
    output = subprocess.check_output([exe], input='\n'.join(lines) + '\n', text=True).splitlines()
    examples, rejected, pairs = {}, [], {}
    for ((family, values), path), line in zip(inputs.items(), output, strict=True):
        example = dict(material=path, family=family,
                       inputs=dict(zip(['vertexfog', *FIELDS[family]], values, strict=True)))
        if line.startswith('rejected '):
            sources = sorted(origins[family, values]) if origins is not None else [path]
            rejected.append(dict(example, reason=line, sources=sources))
            continue
        vs, vd, ps, pd = map(int, line.split())
        _, vertex, pixel = PROGRAMS[family]
        examples.setdefault((vertex, vs, vd), example)
        examples.setdefault((pixel, ps, pd), example)
        pairs.setdefault(((vertex, vs, vd), (pixel, ps, pd)), path)
    return examples, rejected, pairs


def classify(key, vcs):
    program, fixed, dynamic = key
    if program not in vcs:
        return 'unknown'
    index = vcs[program]
    group = index['aliases'].get(str(fixed), fixed)
    return 'present' if dynamic in index['groups'].get(str(group), ()) else 'absent'


def analyze(inventory, audit, vcs, table, exe, game):
    flags, unknown = texture_flags(game, inventory)
    direct, fallback, origins, incompatible = {}, {}, {}, {}
    inputs, counts, excluded = profiles(inventory, flags, direct=direct, fallback=fallback,
                                        origins=origins, incompatible=incompatible)
    examples, rejected, pairs = execute(exe, inputs, origins)
    for keys, example in direct.items():
        for key in keys:
            examples.setdefault(key, example)
        pairs.setdefault(keys, example['material'])
    registered = {(name, int(fixed), int(dynamic)) for _, name, fixed, dynamic, *_ in
                  ROW.findall(table.read_text('ascii'))}
    observed = set(map(tuple, audit['observed']))
    if not registered or not observed or not examples:
        raise ValueError('empty registration, history or fixture set')
    programs = {p for _, vs, ps in PROGRAMS.values() for p in (vs, ps)}
    programs.update(key[0] for keys in direct for key in keys)
    relevant = {k for k in observed if k[0] in programs}
    candidates = [{'key': key, 'vcs': classify(key, vcs), **examples[key]}
                  for key in sorted(examples.keys() - registered)]
    summary = dict(materials=sum(counts.values()), excluded=sum(excluded.values()), fixtures=len(inputs),
                   rejected=len(rejected), modeled=len(examples), modeled_registered=len(examples.keys() & registered),
                   candidates=Counter(row['vcs'] for row in candidates), observed=len(observed),
                   missing_observed=len(observed - registered), relevant=len(relevant),
                   reproduced=len(relevant & examples.keys()))
    affected = {path for r in rejected for path in r['sources']}
    issues = {}
    for prefix, group in [('', inventory['materials']), *[(m + ':', v['overrides']) for m, v in inventory['maps'].items()]]:
        for path, material in group.items():
            key = prefix + path
            missing = sorted({texture_name(material['params'].get(k, '')) for k in ('$basetexture', '$detail')} & set(unknown))
            if missing or key in fallback or key in affected or key in incompatible:
                issues[key] = dict(shader=material['shader'], fallback=key in fallback, rejected=key in affected,
                                   invalid_interface=incompatible.get(key),
                                   unknown_vtf=missing, referenced_by=[name for name, scene in inventory['maps'].items()
                                    if (not prefix or prefix == name + ':') and path in scene.get('materials', [])])
    summary.update(pairs=len(pairs), fallback=len(fallback), direct_pairs=len(direct), invalid_interfaces=len(incompatible),
                   source_issues=len(issues), rejected_materials=len(affected))
    return dict(summary=summary, materials=counts, excluded=excluded, rejected=rejected, unknown_vtf=unknown,
                fallback=fallback, source_issues=issues,
                pairs=[dict(keys=k, material=v) for k, v in sorted(pairs.items())],
                candidates=candidates, modeled=sorted(examples), missing_observed=sorted(observed - registered),
                not_reproduced=sorted(relevant - examples.keys()))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--game', type=Path, default=GAME)
    parser.add_argument('--inventory', type=Path, default=BUILD / 'shader-inventory.json')
    parser.add_argument('--audit', type=Path, default=BUILD / 'campaign-audit.json')
    parser.add_argument('--vcs', type=Path, default=BUILD / 'vcs-keys.json')
    parser.add_argument('--table', type=Path, default=TABLE)
    parser.add_argument('--output', type=Path, default=BUILD / 'material-exec.json')
    parser.add_argument('--candidates', type=Path, help='export VCS-backed candidates to shader_migrate')
    parser.add_argument('--strict', action='store_true')
    args = parser.parse_args()
    BUILD.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=BUILD, prefix='material-exec-') as directory:
        exe = compile_executor(Path(directory))
        result = analyze(*(json.loads(f.read_text('utf8')) for f in (args.inventory, args.audit, args.vcs)),
                         args.table, exe, args.game)
    args.output.write_text(json.dumps(result, indent=2, ensure_ascii=False) + '\n', 'utf8')
    if args.candidates:
        args.candidates.write_text(''.join(':'.join(map(str, row['key'])) + '\n'
                                           for row in result['candidates'] if row['vcs'] == 'present'), 'ascii')
    print(json.dumps(result['summary']))
    if result['missing_observed'] or (args.strict and any(result[k] for k in (
            'not_reproduced', 'candidates', 'excluded', 'source_issues', 'rejected', 'unknown_vtf', 'fallback'))):
        raise SystemExit(1)


if __name__ == '__main__':
    main()
