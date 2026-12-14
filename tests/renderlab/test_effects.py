from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import numpy as np

from scripts import lab_effects as lab


class EffectsTests(unittest.TestCase):
    def setUp(self):
        refs = lab.references()
        self.images = {key: np.dstack((image, np.ones((64,64)))) for key, image in refs.items()}
        self.images['refraction'][...,3] = 0
        self.images['tonemap'][...,3] = .375
        self.images['shadow'][...,3] = refs['shadow'][...,0] > .5
        self.images['smaa_edges'] = self.images['smaa_weights'] = self.images['smaa']

    def checks(self):
        with patch.object(lab, 'read', side_effect=lambda out, name: self.images[name]):
            return {case['name']: case['passed'] for case in lab.evaluate(None)}

    def test_rejects_foreground_and_residual_light(self):
        self.assertTrue(all(self.checks().values()))
        self.images['refraction'][0,0,3] = .5
        self.images['point_off'][32,32,0] = .1
        results = self.checks()
        for name in ('refraction','point_off','point_motion'):
            self.assertFalse(results[name])
        self.assertTrue(results['brdf'])

    def test_bypass_and_local_corruption(self):
        self.images['smaa'] = self.images['smaa_base']
        self.images['bloom'] = self.images['bloom_base']
        self.images['shadow'][0,0,0] = 1
        failed = {name for name, ok in self.checks().items() if not ok}
        self.assertEqual(failed, {'smaa','bloom','shadow'})

    def test_particle_inverse_and_screen_edge_are_independently_required(self):
        particle = self.images['particle']
        np.testing.assert_allclose(particle[...,0] + particle[...,1], 1)
        np.testing.assert_array_equal(particle[0,0,:3], [0,1,0])
        np.testing.assert_array_equal(particle[-1,-1,:3], [1,0,1])
        refraction = self.images['refraction']
        # At the border distortion must vanish even along the other axis.
        np.testing.assert_allclose(refraction[0,31,:2], [31.5/64,.5/64])
        np.testing.assert_allclose(refraction[31,63,:2], [63.5/64,31.5/64])
        particle[31,16,1] = particle[31,16,0]
        refraction[0,31,0] += .125
        failed = {name for name, ok in self.checks().items() if not ok}
        self.assertEqual(failed, {'particle','refraction'})

    def test_post_boundaries(self):
        self.images['viewport'][0,31,0] = .5
        self.images['tonemap'][0,0,3] = 1
        self.images['fog'][31,31,1] = 1
        self.images['adapt'][0,0,0] = 1
        self.images['meter'][24,24,0] = -1
        self.assertEqual({k for k,v in self.checks().items() if not v},
                         {'viewport','tonemap','fog','adapt','meter'})

    def test_bad_readback(self):
        with tempfile.TemporaryDirectory() as temp:
            out = Path(temp)
            for values in (np.zeros(1), np.full((64,64,4), np.nan)):
                values.astype('<f4').tofile(out/'fixture.rgba')
                with self.assertRaises(ValueError):
                    lab.read(out,'fixture')
