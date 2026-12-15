"""PC selector inputs for sprite, eye, depth, and full-screen passes."""
from itertools import product
import re

# The active stock PC library does not register these shader names. CMaterial
# selects Wireframe_DX9 for unknown shaders. Keep the original names visible
# and fail strict coverage even when the wireframe keys are registered.
UNREGISTERED = frozenset((
    'debugfbtexture', 'debuglightingonly', 'vertexnormals', 'showdestalpha', 'yuv',
    'basetimesmod2xenvmap', 'translucentlightmap', 'internalframesync',
    'volumetricfog', 'nekotonemap', 'pbr', 'skyfog',
))
DIRECT = frozenset(('sample4x4', 'sample4x4_blend', 'screenspace_general', 'floattoscreen'))


def direct_keys(shader, params):
    # These four PC helpers bypass the generated pixel index class, bind a
    # VMT-supplied program with static offset 0 and set the dynamic index to 0.
    ps = params.get('$pixshader', '').lower()
    if not re.fullmatch(r'[a-z0-9_]+_ps20b?', ps):
        return None
    if ps.endswith('_ps20'):
        ps += 'b'
    if shader.startswith('sample4x4'):
        vs = 'downsample_vs20'
    else:
        vs = 'screenspaceeffect_vs20'
    static = 0
    if shader == 'screenspace_general':
        if params.get('$vertexshader'):
            return None
        # screenspaceeffect_vs20.inc: VERTEXCOLOR + 2 * TRANSFORMVERTS
        bits = [params.get(key, '0') for key in ('$vertexcolor', '$vertextransform')]
        if not all(b in ('0', '1') for b in bits):
            return None
        static = int(bits[0]) + 2 * int(bits[1])
    return (vs, static, 0), (ps, 0, 0)

PROGRAMS = {
    'showz': ('showz.cpp', 'showz_vs20', 'showz_ps20b'),
    'debugtextureview': ('debugtextureview.cpp', 'debugtextureview_vs20', 'debugtextureview_ps20b'),
    'particlesphere': ('particlesphere_dx9.cpp', 'particlesphere_vs20', 'particlesphere_ps20b'),
    'lightshafts': ('lightshafts_helper.cpp', 'lightshafts_vs30', 'lightshafts_ps30'),
    'downsample': ('downsample.cpp', 'downsample_vs20', 'downsample_ps20b'),
    'downsample_nohdr': ('downsample_nohdr.cpp', 'downsample_vs20', 'downsample_nohdr_ps20b'),
    'hdrselectrange': ('hdrselectrange.cpp', 'hdrselectrange_vs20', 'hdrselectrange_ps20b'),
    'sprite': ('sprite_dx9.cpp', 'sprite_vs20', 'sprite_ps20b'),
    'eyerefract': ('eye_refract_helper.cpp', 'eye_refract_vs30', 'eye_refract_ps30'),
    'modulate': ('modulate_dx9.cpp', 'unlitgeneric_vs30', 'modulate_ps30'),
    'shadowbuild': ('shadowbuild_dx9.cpp', 'unlitgeneric_vs30', 'shadowbuildtexture_ps30'),
    'depthwrite': ('depthwrite.cpp', 'depthwrite_vs30', 'depthwrite_ps30'),
    'monitorscreen': ('monitorscreen_dx9.cpp', 'unlittwotexture_vs20', 'monitorscreen_ps20b'),
    'writez': ('writez_dx9.cpp', 'writez_vs20', 'white_ps20'),
    'writestencil': ('writestencil_dx9.cpp', 'writez_vs20', 'white_ps20'),
    'occlusion': ('occlusion_dx9.cpp', 'writez_vs20', 'black_ps20'),
    'cable': ('cable_dx9.cpp', 'cable_vs20', 'cable_ps20b'),
    'debugluxels': ('debugluxel.cpp', 'debugluxel_vs20', 'debugluxel_ps20b'),
    'motionblur': ('motion_blur_dx9.cpp', 'motion_blur_vs20', 'motion_blur_ps20b'),
    'depthoffield': ('depthoffield_dx9.cpp', 'depth_of_field_vs20', 'depth_of_field_ps20b'),
    'engine_post': ('engine_post_dx9.cpp', 'screenspaceeffect_vs20', 'engine_post_ps20b'),
    'blurfilterx': ('blurfilterx.cpp', 'blurfilter_vs20', 'blurfilter_ps20b'),
    'blurfiltery': ('blurfiltery.cpp', 'blurfilter_vs20', 'blurfilter_ps20b'),
}
for name in ('bloom', 'floatcombine', 'floatcombine_autoexpose', 'colorcorrection', 'hsv', 'filmdust', 'filmgrain'):
    suffix = 'ps20' if name in ('filmdust', 'filmgrain') else 'ps20b'
    PROGRAMS[name] = (name + '.cpp', 'screenspaceeffect_vs20', name + '_' + suffix)

FIELDS = {name: [] for name in PROGRAMS}
ADAPTER = {name: '' for name in PROGRAMS}
FIELDS['showz'] = ['nShadowFilterMode', 'alphaDepth']
ADAPTER['showz'] = 'constexpr int ALPHADEPTH=0; IMaterialVar var{alphaDepth}; IMaterialVar *params[] = {&var};'
FIELDS['debugtextureview'] = ['vertexCompression', 'showAlpha', 'cube']
ADAPTER['debugtextureview'] = """
    constexpr int SHOWALPHA=0;
    IMaterialVar var{showAlpha}; IMaterialVar *params[] = {&var};
    struct Texture { int cube; bool IsCubeMap() const { return cube != 0; } } tex{cube};
    auto pTexture = &tex;
"""
FIELDS['particlesphere'] = ['below']
ADAPTER['particlesphere'] = """
    constexpr bool bDepthBlend=false;
    constexpr int MATERIAL_FOG_LINEAR_BELOW_FOG_Z=1;
    struct Scene { int below; int GetSceneFogMode() const { return below; } } scene{below};
    auto s_pShaderAPI = &scene;
"""
FIELDS['lightshafts'] = ['mode', 'shadows']
ADAPTER['lightshafts'] = """
    struct Config { int mode; int GetShadowFilterMode() const { return mode; } } config{mode};
    auto g_pHardwareConfig = &config;
    struct { int m_bEnableShadows; bool m_bUberlight; } flashlightState{shadows, false};
    auto pFlashlightDepthTexture = shadows ? &shadows : nullptr;
    auto ToolsEnabled = [] { return false; };
"""
FIELDS['downsample_nohdr'] = ['bloomType', 'floatBackBuffer']
ADAPTER['downsample_nohdr'] = """
    constexpr bool bForceSRGBReadAndWrite=false;
    constexpr int BLOOMTYPE=0;
    IMaterialVar var{bloomType}; IMaterialVar *params[] = {&var};
"""

FIELDS['sprite'] = ['shaderFlags', 'bSRGB', 'hdr', 'enabled']
ADAPTER['sprite'] = """
    constexpr int SHADER_USE_VERTEX_COLOR=1, SHADER_USE_CONSTANT_COLOR=2;
    bool bSRGBOutputAdapter=false;
    struct Config { int hdr; int GetHDRType() const { return hdr; } } config{hdr};
    auto g_pHardwareConfig = &config;
    auto IsHDREnabled = [&] { return enabled != 0; };
"""
BONES = """
    struct API { int bones; int GetCurrentNumBones() const { return bones; } } api{numBones};
    auto pShaderAPI = &api;
    int nTessellationMode = 0;
"""
for name, fields in [('eyerefract', 'MATERIAL_VAR_HALFLAMBERT bDrawFlashlightAdditivePass bDiffuseWarp '
                      'bSphereTexKillCombo bRayTraceSphere nShadowFilterMode lights bFlashlightShadows'),
                     ('depthwrite', 'nTreeSwayMode nAlphaClipCombo'), ('modulate', 'bVertexColorOrAlpha'),
                     ('shadowbuild', ''), ('monitorscreen', 'bHasTexture2')]:
    FIELDS[name] = ['numBones', 'vertexCompression'] + fields.split()
    ADAPTER[name] = BONES
ADAPTER['eyerefract'] += """
    struct Light { int m_nNumLights; bool HasDynamicLight() const { return m_nNumLights != 0; } } lightState{lights};
    struct { bool m_bUberlight = false; } flashlightState;
    bool bWorldNormal=false, nFixedLightingMode=false;
    auto ToolsEnabled = [] { return false; };
"""
for name in ('occlusion', 'writez', 'writestencil'):
    FIELDS[name] = ['vertexCompression']
FIELDS['motionblur'] = ['nNumBlurSamples']
for name in ('blurfilterx', 'blurfiltery'):
    FIELDS[name] = ['kernel', 'clearColor']
    ADAPTER[name] = """
        bool bForceSRGBReadAndWrite = false;
        constexpr int KERNEL=0, ENABLECLEARCOLOR=1;
        IMaterialVar k{kernel}, cc{clearColor};
        IMaterialVar *params[] = {&k, &cc};
    """
for name, key in [('depthoffield', 'QUALITY'), ('colorcorrection', 'NUM_LOOKUPS')]:
    FIELDS[name] = ['index']
    ADAPTER[name] = 'constexpr int ' + key + '=0; IMaterialVar var{index}; IMaterialVar *params[] = {&var};'
FIELDS['engine_post'] = ('bConvertFromLinear colCorrectNumLookups bNoiseEnable bVignetteEnable '
                         'bLocalContrastEnable bBlurredVignetteEnable bVomitEnable').split()
ADAPTER['engine_post'] = """
    bool bToolMode=false, bLinearInput=false, bLinearOutput=false, aaEnabled=false;
    bool bConvertToLinear=false, bDesaturateEnable=false;
    constexpr int TV_GAMMA=0;
    IMaterialVar tv{0};
    IMaterialVar *params[] = {&tv};
"""


def fixtures(family, fog, number, flag, texture):
    if family == 'showz':
        for mode in range(3):
            yield fog, mode, flag('alphadepth')
    elif family == 'particlesphere':
        for below in range(2):
            yield fog, below
    elif family == 'debugtextureview':
        for compressed, cube in product(range(2), repeat=2):
            yield fog, compressed, flag('showalpha'), cube
    elif family == 'lightshafts':
        for mode, shadows in product(range(3), range(2)):
            yield fog, mode, shadows
    elif family == 'downsample_nohdr':
        for is_float in range(2):
            yield fog, flag('bloomtype'), is_float
    elif family == 'sprite':
        # Normal, vertex-modulated, and additive (with optional vertex modulation).
        for mode, hdr in product((0, 1, 2 if flag('ignorevertexcolors') else 3), range(3)):
            yield fog, mode, not number('nosrgb', 1), hdr, hdr != 0
    elif family == 'eyerefract':
        lights = [(0, n, 0, 0) for n in range(5)]
        lights += [(1, 0, mode, shadow) for mode, shadow in product(range(3), range(2))]
        for bones, compressed, (flash, count, mode, shadows) in product(range(2), range(2), lights):
            yield (fog, bones, compressed, flag('halflambert'), flash, texture('lightwarptexture'),
                   flag('spheretexkillcombo'), flag('raytracesphere'), mode, count, shadows)
    elif family in ('modulate', 'shadowbuild', 'depthwrite', 'monitorscreen'):
        for bones, compressed in product(range(2), repeat=2):
            if family == 'depthwrite':
                for clip in range(3):
                    yield fog, bones, compressed, int(number('treesway')), clip
            elif family == 'modulate':
                yield fog, bones, compressed, flag('vertexcolor') or flag('vertexalpha')
            elif family == 'monitorscreen':
                yield fog, bones, compressed, texture('texture2')
            else:
                yield fog, bones, compressed
    elif family in ('occlusion', 'writez', 'writestencil'):
        for compressed in range(2):
            yield fog, compressed
    elif family in ('blurfilterx', 'blurfiltery'):
        yield fog, int(number('kernel')), flag('enableclearcolor')
    elif family in ('motionblur', 'depthoffield', 'colorcorrection'):
        for index in range({'motionblur': 15, 'depthoffield': 4, 'colorcorrection': 4}[family]):
            yield fog, index
    elif family == 'engine_post':
        for contrast, blurred in ((0, 0), (1, 0), (1, 1)):
            for linear, count, noise, vignette, vomit in product(range(2), range(4), range(2), range(2), range(2)):
                yield fog, linear, count, noise, vignette, contrast, blurred, vomit
    elif not FIELDS[family]:
        yield (fog,)
    else:
        raise ValueError('missing pass adapter for ' + family)
