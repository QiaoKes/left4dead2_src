"""Stock PC content inventory. Reads mounted archives and map-local overrides in place."""
import argparse
from collections import Counter
from functools import lru_cache
from hashlib import sha256
from io import BytesIO
import json
import posixpath
from pathlib import Path
import re
import struct
import sys
from zipfile import ZipFile, BadZipFile
from zlib import crc32


ROOT = Path(__file__).resolve().parents[1]
GAME = ROOT / 'build/profiles/dev/windows/x64/release/game'
ORDER = ('update', 'left4dead2_dlc3', 'left4dead2_dlc2', 'left4dead2_dlc1', 'left4dead2', 'hl2')
MAX_SIZE = 128 << 20


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def text(b):
    return b.decode('utf-8-sig', 'replace')


def canonical(name):
    name = re.sub('/+', '/', name.replace('\\', '/').lower()).strip('/')
    return posixpath.normpath(name) if name else ''


def material(name):
    return canonical(name).removeprefix('materials/').removesuffix('.vmt')


def cstring(buf, offset):
    require(0 <= offset < len(buf), 'string offset')
    end = buf.find(b'\0', offset)
    require(end >= 0, 'unterminated string')
    return text(buf[offset:end])


def read_at(stream, offset, size):
    require(0 <= size <= MAX_SIZE and offset >= 0, 'invalid range')
    stream.seek(offset)
    result = stream.read(size)
    require(len(result) == size, 'truncated data')
    return result


def archive(path):
    """Iterate VPK v1/v2 directory rows. Never use archive names as file paths."""
    with path.open('rb') as f:
        magic, version, size = struct.unpack('<III', read_at(f, 0, 12))
        require(magic == 0x55aa1234 and version in (1, 2), 'VPK signature/version')
        start = 12 if version == 1 else 28
        tree = read_at(f, start, size)
    cursor = 0

    def token():
        nonlocal cursor
        end = tree.find(b'\0', cursor)
        require(end >= cursor, 'VPK name')
        name = text(tree[cursor:end])
        cursor = end + 1
        return name

    while ext := token():
        while directory := token():
            while base := token():
                crc, preload, index, pos, length, tail = struct.unpack_from('<IHHIIH', tree, cursor)
                cursor += 18
                require(tail == 65535 and cursor+preload <= size, 'VPK entry')
                prefix = tree[cursor:cursor+preload]
                cursor += preload
                if ext.lower() not in ('mdl', 'vmt', 'vtf', 'bsp', 'lmp'):
                    continue
                name = canonical(('' if directory == ' ' else directory+'/') + base+'.'+ext)
                if index == 32767:
                    source = path
                    pos += start + size
                else:
                    source = path.with_name(path.name[:-8]+f'_{index:03}.vpk')
                yield name, (source, pos, length, prefix, crc)
    require(cursor == size, 'VPK tree size')


def unpack(entry):
    source, pos, length, prefix, crc = entry
    data = prefix
    if length:
        with source.open('rb') as stream:
            data += read_at(stream, pos, length)
    require(crc32(data) == crc, 'VPK CRC mismatch')
    return data


def model(data):
    """PC studiohdr_t v44 to 49 keep 64-byte material records on disk."""
    require(data[:4] == b'IDST' and 44 <= struct.unpack_from('<I', data, 4)[0] <= 49, 'MDL version')
    size = struct.unpack_from('<I', data, 76)[0]
    require(220 <= size <= len(data), 'MDL length')
    data = data[:size]
    count, offset, dirs, index = struct.unpack_from('<4I', data, 204)
    require(offset+64*count <= size and index+4*dirs <= size, 'MDL tables')
    paths = [canonical(cstring(data, struct.unpack_from('<I', data, index+4*i)[0])) for i in range(dirs)]
    names = []
    for row in range(offset, offset+64*count, 64):
        names.append(material(cstring(data, row+struct.unpack_from('<i', data, row)[0])))
    return dict(paths=paths, textures=names)


def bsp(stream, patches=()):
    """L4D2 dheader_t version/fileofs/filelen/fourCC. Use BSP-local archive scope."""
    h = read_at(stream, 0, 1036)
    require(h[:4] == b'VBSP' and struct.unpack_from('<I', h, 4)[0] == 21, 'BSP version')

    overrides = {}
    for data in patches:
        start, index, _, size, _ = struct.unpack_from('<5I', data)
        require(index < 64 and start >= 20 and start+size <= len(data), 'external lump header')
        overrides[index] = (start, data[start:start+size])

    def lump(i):
        if i in overrides:
            return overrides[i]
        _, offset, size, packed = struct.unpack_from('<4I', h, 8+16*i)
        require(not packed, f'compressed lump {i}')
        return offset, read_at(stream, offset, size)

    strings = lump(43)[1]
    materials = {material(cstring(strings, o)) for o, in struct.iter_unpack('<I', lump(44)[1])}
    entities = text(lump(0)[1])
    models = {canonical(path) for path in re.findall(r'"model"\s*"([^"]+\.mdl)"', entities, re.I)}
    materials.update(material(path) for path in re.findall(r'"(?:texture|material)"\s*"([^"]+)"', entities, re.I)
                     if not path.isdecimal())
    origin, game = lump(35)
    if game:
        count = struct.unpack_from('<I', game)[0]
        require(count*16+4 <= len(game), 'game lump directory')
        for i in range(count):
            tag, flags, _, offset, size = struct.unpack_from('<4sHHII', game, 4+16*i)
            if tag != b'prps':
                continue
            start = offset-origin
            require(not flags and start >= 0 and size >= 4 and start+size <= len(game), 'static prop lump')
            n = struct.unpack_from('<I', game, start)[0]
            require(4+n*128 <= size, 'static prop count')
            for k in range(start+4, start+4+n*128, 128):
                models.add(canonical(cstring(game[k:k+128], 0)))

    local = {}
    packed = lump(40)[1]
    if packed:
        with ZipFile(BytesIO(packed)) as z:
            for info in z.infolist():
                name = canonical(info.filename)
                if name.endswith(('.vmt', '.mdl', '.vtf')):
                    require(info.file_size <= MAX_SIZE and name not in local, 'BSP archive entry')
                    local[name] = z.read(info) if not name.endswith('.vtf') else None
    return sorted(materials), sorted(models), local


# KeyValues comments, quoted tokens, block values and bare paths.
TOKENS = re.compile(r'\s+|//[^\n]*|"(?:[^"]*)"|[{}]|[^"{}\s]+')


def parse_vmt(data):
    source = text(data).split('\0', 1)[0]
    tokens = []
    pos = 0
    for m in TOKENS.finditer(source):
        require(pos == m.start(), 'unterminated quote')
        token = m[0]
        pos = m.end()
        if not token.isspace() and not token.startswith('//'):
            tokens.append(token[1:-1] if token.startswith('"') else token)
    require(pos == len(source) and len(tokens) > 2, 'empty or malformed VMT')
    index = 1
    flags = set()

    def block(depth):
        nonlocal index
        require(depth < 48 and index < len(tokens) and tokens[index] == '{', 'expected opening brace')
        index += 1
        result = {}
        while index < len(tokens) and tokens[index] != '}':
            key = tokens[index].lower()
            index += 1
            if key.startswith('['):
                flags.add('condition')
                continue
            require(index < len(tokens) and tokens[index] != '}', 'missing value')
            if key in result:
                flags.add('duplicate')
            if key == 'proxies':
                flags.add('proxy')
            if key.startswith('#') or '?' in key or key.startswith(('<', '>')):
                flags.add('condition')
            if tokens[index] == '{':
                result[key] = block(depth+1)
            else:
                result[key] = tokens[index]
                index += 1
        require(index < len(tokens), 'missing closing brace')
        index += 1
        return result

    values = block(0)
    if index != len(tokens):
        flags.add('trailing')
    return tokens[0].lower(), values, flags


def resolve(name, lookup, stack=()):
    require(len(stack) < 32 and name not in stack, 'patch cycle or excessive depth')
    shader, values, flags = lookup(name)
    if shader != 'patch':
        return shader, values, flags, []
    parent = values.get('include')
    require(isinstance(parent, str), 'patch without include')
    parent = material(parent)
    shader, inherited, prior, chain = resolve(parent, lookup, stack+(name,))
    flags = prior | flags
    result = inherited.copy()
    for action, changes in values.items():
        if action == 'include':
            continue
        if action not in ('replace', 'insert') or not isinstance(changes, dict):
            flags.add('patch_operation')
            continue
        for k, value in changes.items():
            if isinstance(value, dict):
                flags.add('nested_patch')
            if action == 'insert' or k in result:
                result[k] = value
    return shader, result, flags, [parent]+chain


def summarize(name, lookup):
    shader, values, flags, chain = resolve(name, lookup)
    fields = {k: str(v).lower() for k, v in values.items() if k.startswith('$') and isinstance(v, str)}
    for key, value in values.items():
        if isinstance(value, dict) and key not in ('proxies', 'fallback'):
            flags.add('nested')
    return dict(shader=shader, params=fields, includes=chain, flags=sorted(flags))


def scan(game, mounts=ORDER):
    inputs, resources, maps, errors = {}, {}, {}, {}
    counts = Counter()
    files = {}
    for mount in mounts:
        root = game/mount
        for folder, ext in [('maps', 'bsp'), ('maps', 'lmp'), ('models', 'mdl'), ('materials', 'vmt'), ('materials', 'vtf')]:
            for p in sorted((root/folder).rglob('*.'+ext)):
                files.setdefault(canonical(p.relative_to(root).as_posix()), (mount, p))
        for pak in sorted(root.glob('pak*_dir.vpk')):
            inputs[pak.relative_to(game).as_posix()] = sha256(pak.read_bytes()).hexdigest()
            for path, entry in archive(pak):
                files.setdefault(path, (mount, entry))
    require(files, 'No mounted content')
    parsed = {}
    models = {}

    def consume(path, data, scoped, vmt, mdl):
        try:
            if path.endswith('.vmt'):
                vmt[material(path)] = parse_vmt(data)
            else:
                mdl[path] = model(data)
        except (ValueError, struct.error) as exc:
            errors[scoped] = str(exc)

    def load(entry):
        return entry.read_bytes() if isinstance(entry, Path) else unpack(entry)

    for path, (mount, entry) in files.items():
        counts[path.rsplit('.', 1)[1]] += 1
        if path.endswith(('.vmt', '.mdl')):
            data = load(entry)
            source = f'{mount}/{path}'
            consume(path, data, source, parsed, models)
            inputs[source] = sha256(data).hexdigest()
    require(parsed, 'No readable stock materials')

    def summaries(items, label):
        @lru_cache(None)
        def lookup(name):
            if name in items:
                return items[name]
            return parsed[name]
        result = {}
        for name in sorted(items):
            try:
                result[name] = summarize(name, lookup)
            except (KeyError, ValueError) as exc:
                errors[label+name] = str(exc)
        return result

    resources = summaries(parsed, 'materials/')
    for path, (mount, entry) in files.items():
        if not path.endswith('.bsp'):
            continue
        # CMapLoadHelper::Init stops at the first missing number. A later
        # file can replace the same lump, including the entity dictionary.
        patches = {}
        while (name := path[:-4] + f'_l_{len(patches)}.lmp') in files:
            origin, override = files[name]
            data = load(override)
            patches[name] = data
            inputs[origin+'/'+name] = sha256(data).hexdigest()
        with entry.open('rb') if isinstance(entry, Path) else BytesIO(load(entry)) as f:
            materials, refs, packed = bsp(f, patches.values())
        map_vmt, map_mdl = {}, {}
        label = path+'!'
        for local, data in packed.items():
            if data is not None:
                consume(local, data, label+local, map_vmt, map_mdl)
                inputs[label+local] = sha256(data).hexdigest()
        counts['local_vmt'] += len(map_vmt)
        counts['local_mdl'] += len(map_mdl)
        local = summaries(map_vmt, label)
        available = resources.keys() | local.keys()
        used = set(materials)
        absent = []
        for ref in refs:
            header = map_mdl.get(ref, models.get(ref))
            if header is None:
                absent.append(ref)
                continue
            for tex in header['textures']:
                candidates = [material(f'{prefix}/{tex}') for prefix in header['paths'] or ['']]
                used.add(next((c for c in candidates if c in available), candidates[0]))
        maps[path] = dict(mount=mount, patches=list(patches), materials=sorted(used), models=refs, missing_models=absent,
                          missing_materials=sorted(used-available), overrides=local, local_models=map_mdl)
    families = Counter(v['shader'] for v in resources.values())
    for scene in maps.values():
        families.update(v['shader'] for v in scene['overrides'].values())
    return dict(schema=1, mounts=mounts, counts=dict(counts), families=families, inputs=inputs,
                materials=resources, models=models, maps=maps, errors=errors)


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--game', type=Path, default=GAME)
    cli.add_argument('--out', type=Path, default=ROOT/'build/shader-inventory.json')
    cli.add_argument('--strict', action='store_true')
    args = cli.parse_args()
    try:
        result = scan(args.game)
        args.out.parent.mkdir(exist_ok=True, parents=True)
        args.out.write_text(json.dumps(result, sort_keys=True, separators=(',', ':'))+'\n', encoding='utf8')
        unresolved = sum(len(m['missing_models'])+len(m['missing_materials']) for m in result['maps'].values())
        print(result['counts'], 'families', len(result['families']), 'errors', len(result['errors']),
              'unresolved references', unresolved)
        if args.strict and (result['errors'] or unresolved):
            sys.exit(2)
    except (OSError, ValueError, struct.error, BadZipFile) as exc:
        sys.exit(str(exc))
