import json
from pathlib import Path
import runpy
import tempfile
import unittest


capture = runpy.run_path(str(Path(__file__).resolve().parents[2] / "scripts/compare-render-captures.py"))


def sample(api, frame=0, draw=0):
    result = dict.fromkeys(capture["SCALARS"], 0)
    result.update({k: [0] * n for k, n in capture["ARRAYS"].items()})
    result.update(version=1, api=api, frame=frame, draw=draw, material="vgui_white",
                  vs=["vs", 16, 0], ps=["ps", 256, 0], passes=1, target="@default", depth="@default",
                  format="80007", samplerMask=1, textures={"0": ["white", 1, 1]},
                  samplers={"0": [0, 3, 3, 3, 2, 2, 0, 1]}, vc="00" * 32, pc="00" * 16)
    return result


class CaptureTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.files = [Path(temp.name, api + ".jsonl") for api in ("dx9", "dx11")]
        self.a, self.b = sample("dx9", 1), sample("dx11", 75, 5)

    def compare(self, a, b):
        for path, rows in zip(self.files, [a, b]):
            path.write_text("".join(json.dumps(x) + "\n" for x in rows), encoding="utf8")
        return capture["compare"](*self.files)

    def test_relative_sequence_and_shared_range(self):
        self.b["pc"] += "11" * 16
        out = self.compare([self.a], [self.b])
        self.assertEqual({}, out["differences"])
        self.assertIn(("pc", 1, 2), out["registerCounts"])

    def test_first_register_is_exact_even_for_signed_zero(self):
        self.b["vc"] = "00" * 19 + "80" + "00" * 12
        out = self.compare([self.a], [self.b])
        self.assertEqual("vc", out["firstField"])
        self.assertEqual(1, out["firstByField"]["vc"]["difference"]["register"])

    def test_missing_draw_and_texture(self):
        self.b["textures"]["0"][0] = "black"
        out = self.compare([self.a, sample("dx9", 1, 2)], [self.b])
        self.assertEqual({"textures": 1, "missingDraw": 1}, out["differences"])
        self.assertEqual(0, out["firstByField"]["textures"]["difference"]["slot"])

    def test_relative_frame_mismatch(self):
        out = self.compare([self.a, sample("dx9", 2)], [self.b, sample("dx11", 77)])
        self.assertEqual({"relativeFrame": 1}, out["differences"])

    def test_inserted_draw_does_not_hide_later_state_difference(self):
        left = [dict(self.a, draw=i, material=m) for i, m in enumerate("abcd")]
        right = [dict(self.b, draw=i, material=m) for i, m in enumerate("axbcd")]
        right[3]["depthWrite"] = 1
        out = self.compare(left, right)
        self.assertEqual({"missingDraw": 1, "depthWrite": 1}, out["differences"])
        self.assertEqual(4, out["pairs"])
        self.assertEqual("x", out["firstByField"]["missingDraw"]["dx11"]["material"])
        self.assertEqual(2, out["firstByField"]["depthWrite"]["dx9"]["draw"])
        self.assertEqual(3, out["firstByField"]["depthWrite"]["dx11"]["draw"])

    def test_repeated_font_draws_and_missing_frame(self):
        left = [dict(self.a, draw=i, vertices=n) for i, n in enumerate([12, 416, 8])]
        right = [dict(self.b, draw=i, vertices=n) for i, n in enumerate([12, 8])]
        left.extend([sample("dx9", 2), sample("dx9", 3)])
        right.append(sample("dx11", 77))
        out = self.compare(left, right)
        self.assertEqual({"missingDraw": 2}, out["differences"])
        self.assertEqual("dx11", out["firstByField"]["missingDraw"]["difference"]["missing"])
        self.assertEqual(1, out["firstByField"]["missingDraw"]["dx9"]["draw"])

    def test_background_substitution_stays_visible(self):
        left = dict(self.a, material="console/background01_widescreen")
        right = dict(self.b, material="console/background02_widescreen")
        for row in (left, right):
            row["textures"]["0"][0] = row["material"]
        out = self.compare([left], [right])
        self.assertEqual({"material": 1, "textures": 1}, out["differences"])

    def test_reorder_is_not_equivalent(self):
        left = [dict(self.a, draw=i, material=m) for i, m in enumerate("abc")]
        right = [dict(self.b, draw=i, material=m) for i, m in enumerate("bac")]
        self.assertTrue(self.compare(left, right)["differences"])

    def test_bad_evidence(self):
        for a in ([], [self.b], [self.a, self.a], [dict(self.a, pc="")],
                  [dict(self.a, textures={})], [dict(self.a, viewport=0)]):
            with self.assertRaises(ValueError):
                self.compare(a, [self.b])

    def test_truncated_line(self):
        self.files[0].write_text(json.dumps(self.a), encoding="utf8")
        with self.assertRaisesRegex(ValueError, "truncated"):
            list(capture["records"](self.files[0], "dx9"))
