import tempfile
from pathlib import Path
import unittest

import numpy as np

from scripts import lab_passes as lab


class PassTests(unittest.TestCase):
    def test_open_and_near_plane_cannot_substitute_for_contact(self):
        flat = np.ones((64, 64, 4))
        contact = flat.copy()
        contact[:, 29:32, :3] = .75
        self.assertTrue(lab._ao(flat, contact)["passed"])
        self.assertFalse(lab._ao(flat, flat)["passed"])
        contact[:, 32:, :3] = .5
        self.assertFalse(lab._ao(flat, contact)["passed"])

    def test_stale_or_leaking_light_is_localized(self):
        dark = np.zeros((64, 64, 4))
        dark[..., 3] = 1
        lit = dark.copy()
        lit[:, 22:32, :3] = [.5, .25, .125]
        scaled = lambda value: lit * [value, value, value, 1]
        cases = [lit, scaled(.8), scaled(.87), scaled(.82), lit, lit, lit, dark, dark]
        self.assertTrue(all(r["passed"] for r in lab._history(*cases)))
        for slot, expected in ((2, "ssgi_reprojection"), (5, "ssgi_rejection"),
                               (6, "ssgi_rejection"), (7, "ssgi_rejection"),
                               (8, "ssgi_occlusion")):
            wrong = list(cases)
            wrong[slot] = cases[slot].copy()
            wrong[slot][0, 26, 0] += .01
            failures = [r["name"] for r in lab._history(*wrong) if not r["passed"]]
            self.assertEqual(failures, [expected])

    def test_feedback_must_reduce_flicker_without_freezing_or_dimming(self):
        raw = np.zeros((8, 64, 64, 3))
        raw[:, :, 22:32] = .75
        raw[1::2, :, 22:32] += .15
        seq = (raw + raw[0]) / 2
        self.assertTrue(lab._sequence(raw, seq, raw[0])["passed"])
        for invalid in (raw, seq * .3, np.broadcast_to(raw[0], raw.shape)):
            self.assertFalse(lab._sequence(raw, invalid, raw[0])["passed"])

    def test_reflection_must_match_geometry_and_replace_only_valid_probe(self):
        empty = np.zeros((64, 64, 4))
        hit = empty.copy()
        hit[lab._expected_hits()] = [1, .5, .25, 1]
        base = empty.copy()
        base[:, :32] = [.25, .25, .25, .75]
        base[:, 32:] = [1, .5, .25, .75]
        final = base.copy()
        final[lab._expected_hits()] = [.4375, .3125, .25, .75]
        self.assertTrue(all(r["passed"] for r in lab._reflection(hit, empty, empty, base, final)))
        self.assertFalse(lab._reflection(hit, hit, empty, base, final)[0]["passed"])
        hit[32, 24] = 0
        bad = lab._reflection(hit, empty, empty, base, final)
        self.assertEqual(bad[0]["metrics"]["wrong_pixels"], 1)
        self.assertTrue(all(not r["passed"] for r in bad))

    def test_invalid_readback(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory)
            for data in (b"partial", np.full((64, 64, 4), np.inf, dtype="<f4").tobytes()):
                (path / "bad.rgba").write_bytes(data)
                with self.assertRaises(ValueError):
                    lab._read(path, "bad")
