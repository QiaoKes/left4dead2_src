"""Stock PC selector fixtures for effects with runtime state."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'scripts'))
import material_effects as effects


def profiles(shader, **params):
    result = []
    for family, values in effects.routes(shader, {'$' + key: v for key, v in params.items()}, {}):
        result.append((family, dict(zip(['vertexfog', *effects.FIELDS[family]], values, strict=True))))
    return result


class MaterialEffectsTests(unittest.TestCase):
    def test_water_cheap_hdr_routes(self):
        rows = profiles('water', refract='1', forcecheap='1')
        self.assertEqual([(family, p['hdr'], p['enabled']) for family, p in rows],
                         [('watercheap', 0, False), ('watercheap', 1, True), ('watercheap', 2, True)])
        self.assertTrue(all(p['bRefraction'] for _, p in rows))

    def test_water_flow_overrides_scroll_and_base(self):
        args = dict(scroll1='[-.5 0 0]', lightmapwaterfog='1', reflecttexture='_rt_waterreflection')
        [(family, p)] = profiles('water', **args)
        self.assertEqual(family, 'water')
        self.assertTrue(p['bHasMultiTexture'])
        self.assertFalse(p['hasFlashlight'] or p['bLightmapWaterFog'])
        rows = profiles('water', **args, basetexture='base', flowmap='flow')
        self.assertEqual([(p['hasFlashlight'], p['bFlashlightShadows']) for _, p in rows],
                         [(0, 0), (1, 0), (1, 1)])
        self.assertTrue(all(p['bLightmapWaterFog'] and not p['bHasBaseTexture'] and
                            not p['bHasMultiTexture'] for _, p in rows))

    def test_pc_sprite_layouts(self):
        rows = profiles('spritecard', depthblend='1', cropfactor='[0.5 1]', distancealpha='1',
                        outline='1', perparticleoutline='1', dualsequence='1')
        self.assertEqual({p['bBlendFrames'] for _, p in rows}, {0, 1})
        self.assertTrue(all(p['bCrop'] and p['bOutLine'] and not p['bDepthBlend'] and
                            not p['bPerParticleOutline'] for _, p in rows))
        [(family, p)] = profiles('spritecard', splinetype='2', blendframes='1', depthblend='1')
        self.assertEqual(family, 'splinecard')
        self.assertFalse(p['bDepthBlend'] or p['bBlendFrames'])

    def test_model_refraction(self):
        rows = profiles('refract', model='1', bluramount='3', envmap='env_cubemap')
        self.assertEqual({(p['numBones'], p['vertexCompression']) for _, p in rows},
                         {(0, 0), (0, 1), (1, 0), (1, 1)})
        self.assertTrue(all(p['blurAmount'] == 1 and p['bHasEnvmap'] for _, p in rows))


if __name__ == '__main__':
    unittest.main()
