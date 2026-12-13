"""Compress only the local 7.2 BGRA8888 courtyard experiment, retaining every authored mip."""
import hashlib
import io
import json
import re
import struct
import sys
from pathlib import Path

import ispc_texcomp as bc
from PIL import Image, ImageChops, ImageStat

PERF = Path(__file__).resolve().parents[1] / "build/perf"
FORMATS = {"albedo": 99, "normal": 83, "roughness": 80, "orm": 98, "detail": 98}


def header(n, dxgi, levels):
    data = bytearray(148)
    data[:4] = b"DDS "
    data[84:88] = b"DX10"
    for offset, value in ((4, 124), (8, 0x81007 if levels == 1 else 0xa1007),
                          (12, n), (16, n), (20, max(n, 4)**2 // (2 if dxgi == 80 else 1)),
                          (28, levels), (76, 32), (80, 4), (108, 0x401008 if levels > 1 else 0x1000),
                          (128, dxgi), (132, 3), (140, 1)):
        struct.pack_into("<I", data, offset, value)
    return data


def encode(image, kind):
    # ISPC BC4 and BC5 take tightly packed R and RG, despite the RGBASurface name.
    n = max(4, image.width)
    if n != image.width:
        tiled = Image.new("RGBA", (n, n))
        for y in range(0, n, image.width):
            for x in range(0, n, image.width):
                tiled.paste(image, (x, y))
        image = tiled
    if kind == "roughness":
        return bc.compress_blocks_bc4(bc.RGBASurface(image.getchannel("G").tobytes(), n, n, n))
    if kind == "normal":
        xy = Image.merge("LA", image.split()[:2])
        return bc.compress_blocks_bc5(bc.RGBASurface(xy.tobytes(), n, n, n*2))
    return bc.compress_blocks_bc7(bc.RGBASurface(image.tobytes(), n, n), bc.BC7EncSettings.from_profile("slow"))


def compress(vtf, kind):
    size = 2048 if kind == "albedo" else 1024
    if (vtf[:16] != struct.pack("<4sIII", b"VTF\0", 7, 2, 80) or
            vtf[16:26] != struct.pack("<HHIH", size, size, 0x80000 if kind == "albedo" else 0, 1) or
            vtf[52:57] != struct.pack("<IB", 12, size.bit_length()) or
            len(vtf) != 80 + 4*(4*size*size-1)//3):
        raise ValueError("Expected a complete courtyard VTF " + kind)
    offset = len(vtf)
    dxgi = FORMATS[kind]
    out = header(size, dxgi, size.bit_length())
    errors = []
    while size:
        start = offset - size*size*4
        image = Image.frombytes("RGBA", (size, size), vtf[start:offset], "raw", "BGRA")
        block = encode(image, kind)
        with Image.open(io.BytesIO(header(size, dxgi, 1) + block)) as decoded:
            channels = "G" if kind == "roughness" else "RG" if kind == "normal" else "RGB"
            delta = [ImageChops.difference(image.getchannel(c), decoded.getchannel(i)) for i, c in enumerate(channels)]
            errors.append([round(ImageStat.Stat(d).rms[0], 4) for d in delta])
        if max(errors[-1]) > 10:
            raise ValueError(f"Unexpected {kind} compression error at {size}: {errors[-1]}")
        out.extend(block)
        size //= 2
        offset = start
    return out, errors


def main(source, run):
    for name in (source, run):
        if not re.fullmatch("[a-z0-9][a-z0-9-]{0,48}", name):
            raise ValueError("Expected safe run names")
    root = PERF / "ai-floor-surface" / source / "full"
    manifest = json.loads((root / "manifest.json").read_text())
    if manifest["variant"] != "full" or manifest["stockMipMax"] != 512:
        raise ValueError("Expected stock-mip full variant")
    folder = PERF / "courtyard-dds"
    for directory in (PERF.parent, PERF, folder):
        directory.mkdir(exist_ok=True)
        if directory.resolve() != directory:
            raise ValueError("Linked output directory")
    out = folder / run
    out.mkdir()
    report = {"source": source, "model": manifest["model"], "codec": "ispc_texcomp " + bc.__version__,
              "profile": "slow", "stockMipMax": 512, "dependencies": manifest["dependencies"], "maps": {}}
    for kind in FORMATS:
        suffix = "orm" if kind == "roughness" else kind
        name = ("materials/concrete/concrete_floor_02.vtf" if kind == "albedo" else
                "materials/enhanced/courtyard/concrete_floor_02_" + suffix + ".vtf")
        vtf = (root / "source" / name).read_bytes()
        sha = hashlib.sha256(vtf).hexdigest()
        if not any(e["file"] == name and e["sha256"] == sha for e in manifest["entries"]):
            raise ValueError("Changed VTF " + name)
        data, errors = compress(vtf, kind)
        (out / (kind + ".dds")).write_bytes(data)
        report["maps"][kind] = {"input": name, "inputSha256": sha, "sha256": hashlib.sha256(data).hexdigest(),
                                "rmse8ByMip": errors}
        print(kind, len(data), errors[0], flush=True)
    (out / "encode.json").write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    main(*sys.argv[1:])
