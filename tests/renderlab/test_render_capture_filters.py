import json
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile
import unittest


HERE = Path(__file__).resolve().parent
SCRIPT = HERE.parents[1] / "scripts/compare-render-captures.py"
fixture = runpy.run_path(str(HERE / "test_render_capture.py"))
compare = fixture["capture"]["compare"]
sample = fixture["sample"]


class CaptureFilters(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.paths = [Path(temp.name, api + ".jsonl") for api in ("dx9", "dx11")]
        self.left = sample("dx9", 20, 31)
        self.right = sample("dx11", 48, 42)

    def write(self, left, right):
        for path, rows in zip(self.paths, (left, right)):
            path.write_text("".join(json.dumps(row) + "\n" for row in rows), encoding="utf8")

    def test_cli_reports_first_selected_draw_with_all_changes(self):
        self.write([dict(self.left, draw=2, material="hud", depthWrite=1),
                    self.left, dict(self.left, draw=35)],
                   [dict(self.right, draw=3, material="hud"),
                    dict(self.right, srgbWrite=1, cull=2), dict(self.right, draw=55, depthWrite=1)])
        result = subprocess.run([sys.executable, "-B", SCRIPT, *self.paths, "--material", "WHITE",
                                 "--shader", "PS"], capture_output=True, text=True)
        self.assertEqual(2, result.returncode, result.stderr)
        report = json.loads(result.stdout)
        self.assertEqual([2, 2], report["records"])
        first = report["firstDifference"]
        self.assertEqual(31, first["dx9"]["draw"])
        self.assertEqual(42, first["dx11"]["draw"])
        self.assertEqual({"srgbWrite", "cull"}, set(first["changes"]))
        self.assertEqual(1, report["differences"]["depthWrite"])

    def test_unmatched_draw_precedes_later_state_difference(self):
        self.write([self.left, dict(self.left, draw=32, material="vgui_black")],
                   [dict(self.right, material="vgui_black", cull=1)])
        report = compare(*self.paths, material="vgui")
        self.assertEqual({"missingDraw": 1, "cull": 1}, report["differences"])
        first = report["firstDifference"]
        self.assertIsNone(first["dx11"])
        self.assertEqual("dx11", first["changes"]["missingDraw"]["missing"])
        missing = compare(*self.paths, material="white")
        self.assertEqual([1, 0], missing["records"])
        self.assertEqual(0, missing["pairs"])

    def test_replaced_program_retains_other_side(self):
        self.write([self.left], [dict(self.right, material="hud", vs=["other", 4, 2])])
        first = compare(*self.paths, material="white", shader="VS")["firstDifference"]
        self.assertEqual("hud", first["dx11"]["material"])
        self.assertEqual({"material", "vs"}, set(first["changes"]))
        for options in (dict(material="white", shader="other"), dict(shader="absent"),
                        dict(material="  ")):
            with self.subTest(options=options), self.assertRaises(ValueError):
                compare(*self.paths, **options)

    def test_reorder_hint_requires_unique_unmatched_key_in_frame(self):
        for order, hint in (("bcda", True), ("bcdaa", False), ("bcd", False)):
            with self.subTest(order=order):
                self.write([dict(self.left, draw=i, material=m) for i, m in enumerate("abcd")],
                           [dict(self.right, draw=i, material=m) for i, m in enumerate(order)])
                first = compare(*self.paths, material="a")["firstDifference"]
                self.assertEqual({"missingDraw": {"missing": "dx11"}}, first["changes"])
                self.assertEqual(hint, "reorderCandidate" in first)
                if hint:
                    self.assertEqual(3, first["reorderCandidate"]["draw"])

        self.write([self.left, dict(self.left, draw=32, material="hud")],
                   [dict(self.right, material="hud"), dict(self.right, frame=49)])
        first = compare(*self.paths, material="white")["firstDifference"]
        self.assertIn("missingDraw", first["changes"])
        self.assertNotIn("reorderCandidate", first)

    def test_frame_origin_survives_filter(self):
        self.write([dict(self.left, material="hud"), dict(self.left, frame=22)],
                   [dict(self.right, material="hud"), dict(self.right, frame=51)])
        first = compare(*self.paths, material="white")["firstDifference"]
        self.assertEqual([2, 3], first["changes"]["relativeFrame"])
        self.assertIsNone(compare(*self.paths, material="hud")["firstDifference"])

    def test_unselected_records_must_still_be_valid(self):
        self.write([self.left, dict(self.left, draw=32, material="hud", pc="")], [self.right])
        with self.assertRaisesRegex(ValueError, "registers"):
            compare(*self.paths, material="white")
