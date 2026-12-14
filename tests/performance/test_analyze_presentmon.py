import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TOOL = ROOT / "scripts/analyze-presentmon.py"
HEADER = "ProcessID,SwapChainAddress,msBetweenPresents,msGPUActive"


class AnalyzePresentMonTest(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)
        self.csv = self.root / "candidate.csv"
        self.baseline = self.root / "baseline.csv"
        self.write("1,a,10,1", "1,a,20,2", "1,a,30,3", "1,a,40,4")
        self.baseline.write_bytes(self.csv.read_bytes())

    def write(self, *rows, header=HEADER):
        self.csv.write_text("\n".join([header, *rows]), encoding="utf-8-sig")

    def invoke(self, *args, code=0):
        result = subprocess.run(
            [sys.executable, str(TOOL), str(self.csv), *map(str, args)],
            text=True,
            capture_output=True,
        )
        self.assertEqual(result.returncode, code, result.stderr or result.stdout)
        self.assertNotIn("Traceback", result.stderr)
        return json.loads(result.stdout) if result.stdout else None

    def test_rank_low_and_average(self):
        output = self.root / "out.json"
        data = self.invoke("--json", output)
        self.assertEqual(data, json.loads(output.read_text(encoding="utf-8")))
        frame = data["candidate"]["metrics"]["msBetweenPresents"]
        self.assertEqual(frame["count"], 4)
        self.assertEqual(frame["p50_ms"], 20)
        self.assertEqual(frame["p95_ms"], 40)
        self.assertEqual(frame["average_fps"], 40)
        self.assertEqual(frame["low1_fps"], 25)

    def test_only_complete_intervals_and_dropped_presents(self):
        self.write(
            "1,a,90,9,100,0", "1,a,70,7,110,0", "1,a,10,1,120,1", "1,a,80,8,130,0",
            header=HEADER + ",QPCTime,Dropped",
        )
        report = self.invoke("--begin-qpc", 110, "--end-qpc", 130)["candidate"]
        self.assertEqual(report["dropped"], 1)
        self.assertEqual(report["metrics"]["msBetweenPresents"]["mean_ms"], 10)
        self.assertEqual(report["metrics"]["msGPUActive"]["count"], 1)
        self.assertEqual(self.invoke()["candidate"]["metrics"]["msGPUActive"]["count"], 3)
        self.invoke("--begin-qpc", 130, code=1)

    def test_invalid_input(self):
        self.write()
        self.invoke(code=1)
        for row in ("2,a,1,1", "1,b,1,1", "1,,1,1", "1,a,NaN,1", "1,a,1,inf", "1,a,1"):
            with self.subTest(row=row):
                self.write("1,a,1,1", row)
                self.invoke(code=1)
        self.write("1,a,1,1,100", "1,a,1,1,100", header=HEADER + ",QPCTime")
        self.invoke(code=1)

    def test_no_substitutes_for_present_intervals(self):
        for field in ("msBetweenDisplayChange", "CPUFrameTime", "msGPUBusy"):
            self.write("1,a,1,1", header=HEADER.replace("msBetweenPresents", field))
            self.invoke(code=1)

    def test_missing_metric_and_zero_baseline(self):
        self.write("1,a,10,1,2", header=HEADER + ",CPUFrameTime")
        self.invoke("--metrics", "frame,cpu", "--baseline", self.baseline, code=1)
        self.baseline.write_text(HEADER + "\n1,a,0,1", encoding="utf-8")
        self.invoke("--baseline", self.baseline, code=1)

    def test_thresholds_and_boundary(self):
        self.write("1,a,42,4")
        self.assertTrue(self.invoke("--baseline", self.baseline)["passed"])
        limits = self.root / "limits.json"
        limits.write_text('{"limits":{"frame":1,"gpu":20}}', encoding="utf-8")
        report = self.invoke("--baseline", self.baseline, "--thresholds", limits, code=2)
        self.assertEqual(report["checks"][0]["limit_pct"], 1)
        self.assertFalse(report["passed"])
        limits.write_text('{"limits":{"frame_p95_pct":1}}', encoding="utf-8")
        self.invoke("--baseline", self.baseline, "--thresholds", limits, code=1)


if __name__ == "__main__":
    unittest.main()
