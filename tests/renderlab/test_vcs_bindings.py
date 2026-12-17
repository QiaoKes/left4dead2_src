"""Synthetic D3D9 token streams for the optional offline SM5 tools."""
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest


TOOLS = Path(__file__).resolve().parents[2] / "build/vcs_translate"
TRANSLATE = TOOLS / "vcs_translate.exe"
LINK = TOOLS / "vcs_link.exe"


def shader(path, *tokens):
    path.write_bytes(struct.pack(f"<{len(tokens) + 1}I", *tokens, 0xffff))


@unittest.skipUnless(TRANSLATE.exists(), "Build vcs_translate first")
class BindingTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(dir=TOOLS)
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)

    def run_tool(self, *args, expected=0):
        result = subprocess.run(args, capture_output=True, timeout=30)
        self.assertEqual(result.returncode, expected, result.stderr)
        return result.stderr

    def test_sparse_registers_and_texture_dimension(self):
        # ps_3_0 mov r0,c31 / if b14 / rep i3 / add r0,r0,c5 / endrep / endif / mov oC0,r0
        shader(self.root / "sparse.bin", 0xffff0300, 0x02000001, 0x800f0000, 0xa0e4001f,
               0x01000028, 0xe0e4080e, 0x01000026, 0xf0e40003, 0x03000002, 0x800f0000,
               0x80e40000, 0xa0e40005, 0x00000027, 0x0000002b, 0x02000001, 0x800f0800, 0x80e40000)
        # ps_3_0 dcl_cube s11 / texld r0,c5,s11 / mov oC0,r0
        shader(self.root / "cube.bin", 0xffff0300, 0x0200001f, 0x98000000, 0xa00f080b,
               0x03000042, 0x800f0000, 0xa0e40005, 0xa0e4080b, 0x02000001, 0x800f0800, 0x80e40000)
        # ps_3_0 dcl vPos.xy / mov oC0,vPos.xyxy
        shader(self.root / "vpos.bin", 0xffff0300, 0x0200001f, 0x80000000, 0x90031000,
               0x02000001, 0x800f0800, 0x90441000)
        self.run_tool(TRANSLATE, self.root)
        sparse = (self.root / "sparse.hlsl").read_text()
        for item in ("register(b0)", "register(b1)", "c31 c[31]", "c5 c[5]",
                     "i3 ireg[3]", "b14 (packedB[3].z != 0)"):
            self.assertIn(item, sparse)
        cube = (self.root / "cube.hlsl").read_text()
        self.assertIn("TextureCube s11_texture : register(t11)", cube)
        self.assertIn("SamplerState s11 : register(s11)", cube)
        self.assertIn("input.m_vPos - float4(0.5, 0.5", (self.root / "vpos.hlsl").read_text())

    def test_overflow_rejects_stale_candidate(self):
        # vs_2_0 mov oPos,c256
        shader(self.root / "bad.bin", 0xfffe0200, 0x02000001, 0xc00f0000, 0xa0e40100)
        stale = self.root / "bad.cso"
        stale.touch()
        self.assertIn(b"register file", self.run_tool(TRANSLATE, self.root, expected=1))
        self.assertFalse(stale.exists())

    @unittest.skipUnless(LINK.exists(), "Build vcs_link first")
    def test_link_fills_gaps_and_rejects_missing_semantic(self):
        pixels = self.root / "pixels"
        pixels.mkdir()
        # vs_2_0 mov oPos,c0 / mov oT0,c1 / mov oT1,c2
        shader(self.root / "vs.bin", 0xfffe0200, 0x02000001, 0xc00f0000, 0xa0e40000,
               0x02000001, 0xe00f0000, 0xa0e40001, 0x02000001, 0xe00f0001, 0xa0e40002)
        self.run_tool(TRANSLATE, self.root)
        for n in (1, 2):
            # ps_2_0 dcl tN / mov oC0,tN
            shader(pixels / "ps.bin", 0xffff0200, 0x0200001f, 0x80000000, 0xb00f0000 + n,
                   0x02000001, 0x800f0800, 0xb0e40000 + n)
            self.run_tool(TRANSLATE, pixels)
            out = self.root / f"linked{n}"
            errors = self.run_tool(LINK, self.root / "vs.hlsl", pixels, out, expected=n - 1)
            if n == 1:
                text = (out / "ps.hlsl").read_text()
                self.assertLess(text.index("TEXCOORD0"), text.index("m_t1 : TEXCOORD1"))
                self.assertTrue((out / "ps.cso").exists())
            else:
                self.assertIn(b"Missing vertex output TEXCOORD2", errors)
                self.assertFalse((out / "ps.cso").exists())


if __name__ == "__main__":
    unittest.main()
