"""PC inputs to the production water, particle and refraction selector blocks."""
import itertools

PROGRAMS = {
    'water': ('water.cpp', 'water_vs20', 'water_ps20b'),
    'watercheap': ('water.cpp', 'watercheap_vs20', 'watercheap_ps20b'),
    'spritecard': ('spritecard.cpp', 'spritecard_vs20', 'spritecard_ps20b'),
    'splinecard': ('spritecard.cpp', 'splinecard_vs20', 'spritecard_ps20b'),
    'refract': ('refract_dx9_helper.cpp', 'refract_vs20', 'refract_ps20b'),
}
FAMILIES = {s: s for s in ('water', 'refract', 'spritecard')}
FIELDS = {
    'water': """bReflection bRefraction above bHasMultiTexture bHasBaseTexture bHasFlowmap
                debug hasFlashlight bLightmapWaterFog bFlashlightShadows""".split(),
    'watercheap': 'bRefraction noFresnel multi bHasFlowmap debug hdr enabled'.split(),
    'refract': """bIsModel bColorModulate blurAmount bFadeOutOnSilhouette bHasEnvmap
                  bRefractTintTexture bMasked bSecondaryNormal bHasSpitterNoiseTexture
                  numBones vertexCompression""".split(),
}
FIELDS['spritecard'] = FIELDS['splinecard'] = """
bFog bSecondSequence bZoomSeq2 bAdditive2ndTexture bExtractGreenAlpha bDepthBlend bBlendFrames
maxLum bCrop bPackedInterpolator bPerParticleOutline bAddSelf blendMode bUseRampTexture
bInverseDepthBlend bMod2X bColorLerpPS bDistanceAlpha bOutLine nOrientation""".split()

_WATER = """
    int nNormalDecodeMode = 0;
    auto clamp = [](int i, int low, int high) { return i < low ? low : i > high ? high : i; };
"""
ADAPTER = {
    'water': _WATER + """
        enum { ABOVEWATER, FLOW_DEBUG };
        IMaterialVar a{above}, d{debug};
        IMaterialVar *params[]{&a, &d};
    """,
    'watercheap': _WATER + """
        enum { NOFRESNEL, FLOW_DEBUG, SCROLL1 };
        struct Var : IMaterialVar { void GetVecValue(int *out, int) const { *out = value; } };
        Var f{{noFresnel}}, d{{debug}}, scroll{{multi}};
        Var *params[]{&f, &d, &scroll};
        struct Config { int hdr; int GetHDRType() const { return hdr; } } config{hdr};
        auto g_pHardwareConfig = &config;
        struct Vector4D { int x; int *Base() { return &x; } };
        auto fabs = [](int x) { return x < 0 ? -x : x; };
        auto IsHDREnabled = [enabled]() { return enabled != 0; };
        bool bBlend = false;
    """,
    'refract': """
        struct API { int bones; int GetCurrentNumBones() const { return bones; } } api{numBones};
        auto pShaderAPI = &api;
        int nNormalDecodeMode=0;
        bool bShaderSRGBConvert=false, bMirrorAboutViewportEdges=false;
    """,
}
ADAPTER['spritecard'] = ADAPTER['splinecard'] = """
    enum { MAXLUMFRAMEBLEND1, SEQUENCE_BLEND_MODE };
    IMaterialVar maxLumParam{maxLum}, blendParam{blendMode};
    IMaterialVar *params[]{&maxLumParam, &blendParam};
    struct Config { int GetDXSupportLevel() const { return 95; } } config;
    auto g_pHardwareConfig = &config;
    bool bUseInstancing=false, bShaderSrgbRead=false;
    bool bSoftEdges=bOutLine; // spritecard.cpp tests OUTLINE for both selectors
"""


def routes(shader, params, flags):
    def number(name, default=0):
        return float(params.get('$' + name, default))

    def flag(name, default=0):
        return int(number(name, default)) != 0

    def texture(name):
        return bool(params.get('$' + name))

    def vector(name, default):
        return [float(x) for x in params.get('$' + name, default).strip(' []{}').split()]

    if shader == 'water':
        reflect, refract = texture('reflecttexture'), flag('refract')
        flow, debug = texture('flowmap'), int(number('flow_debug'))
        scroll = vector('scroll1', '0')[0] != 0
        if flag('forcecheap') or not (reflect or refract):
            for hdr in (0, 1, 2):
                yield 'watercheap', (0, refract, flag('nofresnel'), scroll, flow, debug, hdr, hdr != 0)
            return
        base, multi = texture('basetexture') and not flow, scroll and not flow
        # DrawReflectionRefraction suppresses flashlight and lightmap fog for these UV layouts.
        simple = base or multi
        for light, shadows in [(0, 0)] if simple else [(0, 0), (1, 0), (1, 1)]:
            yield 'water', (0, reflect, refract, flag('abovewater', 1), multi, base, flow, debug,
                            light, not simple and flag('lightmapwaterfog'), shadows)
    elif shader == 'refract':
        model = flag('model')
        for bones, compressed in itertools.product(range(2), repeat=2) if model else [(0, 0)]:
            yield 'refract', (0, model, flag('vertexcolormodulate'), min(1, max(0, int(number('bluramount')))),
                              flag('fadeoutonsilhouette'), texture('envmap'), texture('refracttinttexture'),
                              flag('masked'), texture('normalmap2'), texture('spitternoisetexture'), bones, compressed)
    elif shader == 'spritecard':
        spline = flag('splinetype')
        translucent = not flag('opaque')
        dual = translucent and flag('dualsequence')
        green = translucent and flag('extractgreenalpha')
        frames = translucent and not spline and flag('blendframes', 1)
        lum = translucent and flag('maxlumframeblend1')
        lerp = flag('vertexcolorlerp')
        distance = flag('distancealpha')
        orientation = min(3, max(0, int(number('orientation'))))
        # PC spritecard.cpp keeps DEPTHBLEND off even for VMTs requesting feathering.
        # Sweep animation on/off for historical particle draws using the same layouts.
        for animate in range(1 + int(frames)):
            packed = lerp and not (green or dual or animate or lum)
            yield 'splinecard' if spline else 'spritecard', (
                0, number('vertexfogamount') != 0, dual, translucent and number('zoomanimateseq2') > 1,
                translucent and number('addbasetexture2') != 0, green, 0, animate, lum,
                vector('cropfactor', '1 1')[:2] != [1, 1], packed,
                distance and not dual and flag('perparticleoutline'), translucent and number('addself') != 0,
                int(number('sequence_blend_mode')) if dual else 0, translucent and texture('ramptexture'),
                translucent and flag('inversedepthblend'), flag('mod2x'), lerp, distance,
                distance and flag('outline'), orientation)
    else:
        raise ValueError('unsupported effect ' + shader)
