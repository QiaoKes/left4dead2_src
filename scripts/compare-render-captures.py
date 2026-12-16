"""Compare paired Source draw traces. Exit 0 equal, 1 invalid, 2 differences."""
import argparse
from collections import Counter
from difflib import SequenceMatcher
from itertools import groupby, zip_longest
import json
from pathlib import Path
import re
import struct
import sys


SCALARS = ("frame", "draw", "pass", "passes", "primitive", "vertices", "indices", "base",
           "first", "depthFunc", "bias", "depthWrite", "alphaFunc", "alphaRef", "writeMask",
           "cull", "srgbWrite", "samplerMask", "srgbRead")
ARRAYS = {"viewport": 4, "blend": 6, "scissor": 5, "stencil": 8}
FIELDS = ("material", "pass", "passes", "vs", "ps", "primitive", "format", "vertices",
          "indices", "base", "first", "viewport", "target", "depth", "depthFunc", "bias",
          "depthWrite", "alphaFunc", "alphaRef", "writeMask", "cull", "srgbWrite",
          "samplerMask", "srgbRead", "blend", "scissor", "stencil", "textures", "samplers", "vc", "pc")


def triple(value):
    return (isinstance(value, list) and len(value) == 3 and isinstance(value[0], str)
            and all(type(i) is int for i in value[1:]))


def validate(row, api):
    if not isinstance(row, dict) or row.get("version") != 1 or row.get("api") != api:
        raise ValueError("wrong capture schema or API")
    for k in SCALARS:
        if type(row.get(k)) is not int:
            raise ValueError(f"invalid {k}")
    if min(row["frame"], row["draw"], row["pass"]) < 0 or row["pass"] >= row["passes"]:
        raise ValueError("invalid frame/draw/pass")
    for k in ("material", "target", "depth", "format"):
        if not isinstance(row.get(k), str):
            raise ValueError(f"invalid {k}")
    if not re.fullmatch("[0-9a-f]{1,16}", row["format"]):
        raise ValueError("invalid vertex format")
    for k in ("vs", "ps"):
        if not triple(row.get(k)):
            raise ValueError(f"invalid {k} program")
    for k, size in ARRAYS.items():
        a = row.get(k)
        if not isinstance(a, list) or len(a) != size or any(type(i) is not int for i in a):
            raise ValueError(f"invalid {k}")
    mask = row["samplerMask"]
    tex = row.get("textures")
    if (not 0 <= mask < 65536 or not isinstance(tex, dict)
            or set(tex) != {str(i) for i in range(16) if mask & (1 << i)}
            or not all(triple(v) for v in tex.values())):
        raise ValueError("invalid texture slots")
    samplers = row.get("samplers")
    if (not isinstance(samplers, dict) or set(samplers) != set(tex)
            or any(not isinstance(v, list) or len(v) != 8 or any(type(x) is not int for x in v)
                   for v in samplers.values())):
        raise ValueError("invalid sampler states")
    for k in ("vc", "pc"):
        value = row.get(k)
        if (not isinstance(value, str) or len(value) % 32 or not 32 <= len(value) <= 8192
                or not re.fullmatch("[0-9a-f]+", value)):
            raise ValueError(f"invalid or absent {k} registers")


def records(path, api):
    previous = None
    with path.open("rb") as stream:
        for line, raw in enumerate(stream, start=1):
            try:
                if line > 4096 or len(raw) > 131072 or not raw.endswith(b"\n"):
                    raise ValueError("truncated record or capture limit exceeded")
                row = json.loads(raw)
                validate(row, api)
                order = row["frame"], row["draw"]
                if previous is not None and order <= previous:
                    raise ValueError("record order is not strictly increasing")
                previous = order
                yield row
            except ValueError as exc:
                raise ValueError(f"{path}:{line}: {exc}") from exc
    if previous is None:
        raise ValueError(f"{path}: empty capture")


def location(row):
    return {k: row[k] for k in ("frame", "draw", "material", "pass", "vs", "ps")} if row else None


def delta(field, a, b):
    if field in ("vc", "pc"):
        # Compare the common register file without inventing zeroes for DX9's
        # inaccessible tail. Record both sizes independently in the result.
        end = min(len(a), len(b))
        for offset in range(0, end, 32):
            pair = [v[offset:offset+32] for v in (a, b)]
            if pair[0] != pair[1]:
                floats = [[repr(x) for x in struct.unpack("<4f", bytes.fromhex(v))] for v in pair]
                return {"register": offset // 32, "bits": pair, "float4": floats}
        return None
    if field in ("textures", "samplers"):
        for slot in sorted(set(a) | set(b), key=int):
            if a.get(slot) != b.get(slot):
                return {"slot": int(slot), "dx9": a.get(slot), "dx11": b.get(slot)}
        return None
    return None if a == b else {"dx9": a, "dx11": b}


def aligned(left, right, key):
    # Anchor unchanged runs, compare substitutions field by field and retain
    # unmatched draws on either side. Repeated UI quads are valid anchors.
    a, b = [key(x) for x in left], [key(x) for x in right]
    start, stop = 0, min(len(a), len(b))
    while start < stop and a[start] == b[start]:
        yield left[start], right[start]
        start += 1
    tail = 0
    while start + tail < stop and a[-1-tail] == b[-1-tail]:
        tail += 1
    i, j = len(a) - tail, len(b) - tail
    matcher = SequenceMatcher(None, a[start:i], b[start:j], autojunk=False)
    for _, x, y, u, v in matcher.get_opcodes():
        yield from zip_longest(left[start+x:start+y], right[start+u:start+v])
    yield from zip(left[i:], right[j:])


def frames(path, api):
    origin = None
    for frame, rows in groupby(records(path, api), key=lambda r: r["frame"]):
        if origin is None:
            origin = frame
        yield frame - origin, list(rows)


def draw_key(row):
    # Avoid backend-specific buffer offsets, samplers and constants as anchors.
    return (row["material"], row["pass"], row["primitive"], row["vertices"], row["indices"],
            tuple(sorted((slot, tex[0]) for slot, tex in row["textures"].items())))


def paired_draws(reference, candidate):
    left, right = list(frames(reference, "dx9")), list(frames(candidate, "dx11"))
    for a, b in aligned(left, right, key=lambda frame: frame[0]):
        for x, y in aligned(a[1] if a else [], b[1] if b else [], draw_key):
            yield x, y


def compare(reference, candidate, *, material=None, shader=None):
    filters = {"material": material, "shader": shader}
    if any(value is not None and not value.strip() for value in filters.values()):
        raise ValueError("empty material or shader filter")
    material = (material or "").casefold()
    shader = (shader or "").casefold()

    def selected(row):
        return (row is not None and material in row["material"].casefold()
                and any(shader in row[stage][0].casefold() for stage in ("vs", "ps")))

    counts = Counter()
    sizes = set()
    first = {}
    first_difference = None
    unmatched = {}
    first_unmatched = None
    pairs = 0
    totals = [0, 0]
    origins = [None, None]
    for a, b in paired_draws(reference, candidate):
        # Preserve frame zero and the alignment anchors of the full capture.
        # A replacement may match on just one side. Keep both draws as evidence.
        for i, row in enumerate((a, b)):
            if row and origins[i] is None:
                origins[i] = row["frame"]
        if not selected(a) and not selected(b):
            continue
        for i, row in enumerate((a, b)):
            if row:
                totals[i] += 1
        changes = {}
        if not a or not b:
            changes["missingDraw"] = {"missing": "dx9" if not a else "dx11"}
            # Only suggest a reorder for a unique unmatched key on each
            # side of this relative frame. Never suppress the order mismatch.
            side = 0 if a else 1
            row = a or b
            key = row["frame"] - origins[side], draw_key(row)
            if first_difference is None:
                first_unmatched = side, key
            if first_unmatched and key == first_unmatched[1]:
                unmatched[side] = location(row) if side not in unmatched else None
        else:
            pairs += 1
            times = [a["frame"] - origins[0], b["frame"] - origins[1]]
            if times[0] != times[1]:
                changes["relativeFrame"] = times
            for k in FIELDS:
                if k in ("vc", "pc"):
                    sizes.add((k, len(a[k]) // 32, len(b[k]) // 32))
                change = delta(k, a[k], b[k])
                if change is not None:
                    changes[k] = change
        if changes and first_difference is None:
            first_difference = {"dx9": location(a), "dx11": location(b), "changes": changes}
        for k, details in changes.items():
            counts[k] += 1
            if k not in first:
                first[k] = {"dx9": location(a), "dx11": location(b), "difference": details}
    if not any(totals):
        raise ValueError("no matching draws in either capture")
    if first_unmatched and unmatched.get(0) and unmatched.get(1):
        first_difference["reorderCandidate"] = unmatched[1 - first_unmatched[0]]
    return {"records": totals, "pairs": pairs, "firstField": next(iter(first), None),
            "firstDifference": first_difference, "filters": filters,
            "differences": dict(counts), "firstByField": first,
            "registerCounts": sorted(sizes),
            "scope": "ordered selected draws aligned by relative frame, material, pass, geometry and texture names, common register ranges only"}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("dx9", type=Path)
    parser.add_argument("dx11", type=Path)
    parser.add_argument("--material", help="case-insensitive material substring on either side of a pair")
    parser.add_argument("--shader", help="case-insensitive VS or PS substring on the same draw")
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    try:
        result = compare(args.dx9, args.dx11, material=args.material, shader=args.shader)
        content = json.dumps(result, ensure_ascii=True, indent=2)
        if args.output:
            with args.output.open("x", encoding="utf8") as report:
                report.write(content + "\n")
            print("firstField", result["firstField"], "differences", result["differences"])
        else:
            print(content)
        return 2 if result["differences"] else 0
    except (ValueError, OSError) as exc:
        print(exc, file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
