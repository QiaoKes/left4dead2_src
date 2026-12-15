"""Read PC v6 combination IDs, optionally collecting DX9 bytecode in memory.

Format from 491f7e1 shader_vcs_version.h and vertexshaderdx8.cpp:2584-2667,
3006-3019. The physical block stores a dynamic number, not a combined key.
"""
import bz2
from hashlib import sha256
import lzma
import struct

LIMIT = 1 << 17


def require(condition, message):
    if not condition:
        raise ValueError(message)


def unpack(kind, data):
    if kind == 2:
        require(len(data) <= LIMIT, 'raw block too large')
        return data
    if kind == 0:
        decoder = bz2.BZ2Decompressor()
        raw = decoder.decompress(data, max_length=LIMIT+1)
        require(decoder.eof and not decoder.unused_data and len(raw) <= LIMIT, 'invalid bzip block')
        return raw
    require(kind == 1 and len(data) >= 17, 'invalid block type')
    marker, size, packed, props, dictionary = struct.unpack_from('<4sIIBI', data)
    require(marker == b'LZMA' and size <= LIMIT and packed == len(data)-17, 'invalid LZMA header')
    require(dictionary <= 1 << 24 and props < 225, 'invalid LZMA properties')
    options = dict(id=lzma.FILTER_LZMA1, lc=props % 9, lp=props//9 % 5, pb=props//45,
                   dict_size=max(dictionary, 4096))
    decoder = lzma.LZMADecompressor(format=lzma.FORMAT_RAW, filters=[options])
    # Valve raw streams may not carry an end marker.
    raw = decoder.decompress(data[17:], max_length=size)
    require(len(raw) == size and not decoder.unused_data, 'incorrect LZMA output size')
    return raw


def dynamic_ids(data, count, bytecodes=None):
    pos, keys = 0, set()
    while pos + 4 <= len(data):
        tag, = struct.unpack_from('<I', data, pos)
        pos += 4
        if tag == 0xffffffff:
            require(pos == len(data) and keys, 'bad end marker')
            return sorted(keys)
        end = pos + (tag & 0x3fffffff)
        require(pos < end <= len(data), 'invalid block length')
        raw = unpack(tag >> 30, data[pos:end])
        pos, i = end, 0
        while i < len(raw):
            require(i+8 <= len(raw), 'truncated dynamic key')
            key, length = struct.unpack_from('<II', raw, i)
            i += 8 + length
            require(length > 0 and i <= len(raw) and key < count and key not in keys,
                    'invalid dynamic record')
            keys.add(key)
            if bytecodes is not None:
                bytecodes[key] = raw[i-length:i]
    raise ValueError('missing block end marker')


def decode_vcs(data, dims, bytecodes=None):
    require(len(data) >= 40, 'truncated header')
    version, total, stride, _, _, count, crc = struct.unpack_from('<7I', data)
    require(version == 6 and 0 < count <= (len(data)-32)//8, 'unsupported VCS header')
    expected, dynamic = 1, 1
    for dim in dims.values():
        expected *= dim['maximum']+1
        if dim['kind'] == 'dynamic':
            dynamic *= dim['maximum']+1
    # The retail infected variants have a larger static space. The frozen
    # runtime divides by the VCS stride in FindCombo, so numeric presence can
    # still be checked when the stride agrees, not semantic equivalence.
    require(total >= expected and stride == dynamic and total % stride == 0,
            'VCS layout differs from .inc')
    index = list(struct.iter_unpack('<II', data[28:28+8*count]))
    require(index[-1] == (0xffffffff, len(data)), 'bad static sentinel')
    duplicates, = struct.unpack_from('<I', data, 28+8*count)
    start = 32+8*count
    require(start+8*duplicates == index[0][1], 'bad alias count')
    groups = {}
    for (key, pos), (next_key, end) in zip(index, index[1:]):
        require(key < next_key and key*stride < total and pos < end <= len(data), 'invalid static key')
        records = {} if bytecodes is not None else None
        groups[key*stride] = dynamic_ids(data[pos:end], stride, records)
        if bytecodes is not None:
            bytecodes[key*stride] = records
    aliases = {}
    for key, original in struct.iter_unpack('<II', data[start:index[0][1]]):
        fixed = key*stride
        require(fixed < total and fixed not in aliases and fixed not in groups and original*stride in groups,
                'invalid alias')
        aliases[fixed] = original*stride
    return groups, aliases, dict(sha256=sha256(data).hexdigest(), crc32=f'{crc:08x}',
                                 blocks=len(groups), aliases=len(aliases), total=total, stride=stride,
                                 same_layout_size=total == expected)


def catalog(path, dims, registered):
    groups, aliases, summary = decode_vcs(path.read_bytes(), dims)
    space = 1
    for dim in dims.values():
        space *= dim['maximum'] + 1
    missing = sorted((s, d) for s, d in registered if d not in groups.get(aliases.get(s, s), ()))
    summary.update(allowed=sum(len(g) for s, g in groups.items() if s < space) +
                   sum(len(groups[k]) for s, k in aliases.items() if s < space),
                   covered=len(registered)-len(missing), not_in_vcs=missing)
    summary['remaining'] = summary['allowed'] - summary['covered']
    return summary, dict(groups=groups, aliases=aliases)
