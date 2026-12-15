"""Pack the audited FXC headers into a self-contained SM5 archive (little endian)."""
import argparse
import bz2
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
from pathlib import Path
import re
import struct
import tempfile

MAGIC = b'L4D2SM5\0'
VERSION = 1
BLOCK = 128 * 1024
ROW = re.compile(r'\{(true|false), "([a-z0-9_]+)", (\d+), (\d+), '
                 r'\{(sm5_[a-f0-9]+), sizeof\(\5\), (true|false)\}\},')


def bytecode(path, vertex):
    source = path.read_bytes().rsplit(b'{', 1)[-1].partition(b'};')[0]
    code = bytes(map(int, source.replace(b',', b' ').split()))
    if len(code) < 36 or code[:4] != b'DXBC' or len(code) % 4:
        raise ValueError(f'{path}: invalid DXBC')
    length, chunks = struct.unpack_from('<II', code, 24)
    if length != len(code) or chunks > (length-32)//4:
        raise ValueError(f'{path}: invalid DXBC length')
    stages = []
    for offset in struct.unpack_from(f'<{chunks}I', code, 32):
        tag, size = struct.unpack_from('<4sI', code, offset)
        if offset < 32 + 4*chunks or offset + 8 + size > length:
            raise ValueError(f'{path}: invalid DXBC chunk')
        if tag in (b'SHEX', b'SHDR'):
            stages.append(struct.unpack_from('<I', code, offset+8)[0])
    if stages != [0x10050 if vertex else 0x50]:
        raise ValueError(f'{path}: unexpected shader stage or version')
    return code


def pack(table):
    names, records, codes = bytearray(), bytearray(), bytearray()
    offsets, ids, symbols = {}, {}, {}
    blocks = []
    previous = None
    # Pack only referenced symbols. An older FXC header in the build
    # directory must never resurrect a removed combo.
    rows = table.read_text(encoding='ascii').split('static const Variant kVariants[] = {\n')[1]
    if not rows.endswith('\n};\n'):
        raise ValueError('truncated SM5 manifest')
    for line in rows[:-4].splitlines():
        match = ROW.fullmatch(line.strip())
        if not match:
            raise ValueError('invalid SM5 manifest row: ' + line[:120])
        stage, name, fixed, dynamic, symbol, color = match.groups()
        vertex = stage == 'true'
        key = vertex, name, int(fixed), int(dynamic)
        if previous and key <= previous or max(key[2:]) > 0x7fffffff:
            raise ValueError(f'invalid or unordered key {key}')
        previous = key
        if name not in offsets:
            offsets[name] = len(names)
            names.extend(name.encode('ascii') + b'\0')
        if symbol not in symbols:
            code = bytecode(table.with_name(symbol + '.h'), vertex)
            if code not in ids:
                if len(code) > BLOCK:
                    raise ValueError(f'oversized shader {symbol}')
                if not blocks or len(blocks[-1]) + len(code) > BLOCK:
                    blocks.append(bytearray())
                ids[code] = len(ids)
                codes.extend(struct.pack('<3I', len(blocks)-1, len(blocks[-1]), len(code)))
                blocks[-1].extend(code)
            symbols[symbol] = (vertex, ids[code])
        if symbols[symbol][0] != vertex:
            raise ValueError(f'mixed shader stages for {symbol}')
        flags = (offsets[name] << 2) | (vertex << 1) | (color == 'true')
        records.extend(struct.pack('<4I', flags, *key[2:], symbols[symbol][1]))
    if not records:
        raise ValueError('empty SM5 manifest')
    # Each block has its own bzip2 stream. A miss only decompresses one
    # block, and identical bytecode is stored once across all families.
    directory, payload = bytearray(), bytearray()
    with ThreadPoolExecutor(max_workers=6) as pool:
        for raw, packed in zip(blocks, pool.map(lambda data: bz2.compress(data, 2), blocks)):
            directory.extend(struct.pack('<2I', len(raw), len(packed)))
            payload.extend(packed)
    header = struct.pack('<8s6I', MAGIC, VERSION, len(names), len(records)//16,
                         len(ids), len(blocks), len(payload))
    body = b''.join((names, records, codes, directory, payload))
    return header + sha256(header + body).digest() + body


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('table', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    content = pack(args.table)
    output = args.output
    output.parent.mkdir(parents=True, exist_ok=True)
    if not output.is_file() or output.read_bytes() != content:
        with tempfile.NamedTemporaryFile(dir=output.parent, delete=False) as tmp:
            temp = Path(tmp.name)
            tmp.write(content)
        try:
            temp.replace(output)
        finally:
            temp.unlink(missing_ok=True)
    count, codes, blocks = struct.unpack_from('<3I', content, 16)
    print(f'SM5: {count} variants, {codes} DXBC, {blocks} blocks, {len(content)} bytes')


if __name__ == '__main__':
    main()
