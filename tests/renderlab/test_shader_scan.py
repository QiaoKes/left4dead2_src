"""Hermetic stock content inventory and C++ shader selector tests."""
from io import BytesIO
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from zipfile import ZipFile
from zlib import crc32

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'scripts'))
import combo_analyzer as combo
import shader_scan as scan


def archive(path, version, embedded, data):
    body = data[2:]
    tree = (b'vmt\0materials\0stone\0' +
            struct.pack('<IHHIIH', crc32(data), 2, 32767 if embedded else 0, 0, len(body), 65535) +
            data[:2] + b'\0\0\0')
    header = struct.pack('<III', 0x55aa1234, version, len(tree))
    if version == 2:
        header += struct.pack('<4I', len(body) if embedded else 0, 0, 0, 0)
    path.write_bytes(header + tree + (body if embedded else b''))
    if not embedded:
        path.with_name('pak01_000.vpk').write_bytes(body)


def scene():
    h = bytearray(1036)
    struct.pack_into('<4sI', h, 0, b'VBSP', 21)

    def lump(n, payload):
        struct.pack_into('<4I', h, 8+16*n, 0, len(h), len(payload), 0)
        h.extend(payload)

    lump(43, b'Stone\0')
    lump(44, bytes(4))
    lump(0, b'"model" "models/brick.mdl" "material" "3"')
    lump(35, struct.pack('<I4sHHIII128s', 1, b'prps', 0, 9, len(h)+20, 132, 1, b'models/stone.mdl'))
    pack = BytesIO()
    with ZipFile(pack, 'w') as z:
        z.writestr('materials/stone.vmt', b'Patch { include "materials/base.vmt" insert { $envmap foo } }')
    lump(40, pack.getvalue())
    return h


class ToolTests(unittest.TestCase):
    def test_external_entities_override_in_mount_order(self):
        def patch(name):
            data = b'"model" "models/' + name + b'.mdl"'
            return struct.pack('<5I', 20, 0, 0, len(data), 1)+data
        _, refs, _ = scan.bsp(BytesIO(scene()), [patch(b'early'), patch(b'late')])
        self.assertIn('models/late.mdl', refs)
        self.assertNotIn('models/early.mdl', refs)
        with self.assertRaises(ValueError):
            scan.bsp(BytesIO(scene()), [patch(b'bad')[:-1]])

    def test_split_and_embedded_crc(self):
        with tempfile.TemporaryDirectory() as tmp:
            file = Path(tmp)/'pak01_dir.vpk'
            for version in (1, 2):
                for embedded in (False, True):
                    data = b'LightmappedGeneric { }'
                    archive(file, version, embedded, data)
                    entry = dict(scan.archive(file))['materials/stone.vmt']
                    self.assertEqual(scan.unpack(entry), data)
                    with self.assertRaisesRegex(ValueError, 'CRC'):
                        scan.unpack((*entry[:-1], 0))

    def test_order_and_local_patch(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root/'update/materials').mkdir(parents=True)
            (root/'left4dead2/maps').mkdir(parents=True)
            archive(root/'left4dead2/pak01_dir.vpk', 1, True, b'Ignored { }')
            (root/'update/materials/stone.vmt').write_text('UnlitGeneric { }')
            (root/'update/materials/base.vmt').write_text('LightmappedGeneric { "$detail" "abc" }')
            (root/'left4dead2/maps/a.bsp').write_bytes(scene())
            result = scan.scan(root, ('update', 'left4dead2'))
            self.assertEqual(result['materials']['stone']['shader'], 'unlitgeneric')
            level = result['maps']['maps/a.bsp']
            self.assertEqual(level['materials'], ['stone'])
            self.assertEqual(level['models'], ['models/brick.mdl', 'models/stone.mdl'])
            row = level['overrides']['stone']
            self.assertEqual(row['shader'], 'lightmappedgeneric')
            self.assertEqual(row['params'], {'$detail': 'abc', '$envmap': 'foo'})

    def test_malformed_map_and_archive(self):
        data = scene()
        struct.pack_into('<I', data, 8+16*43+4, len(data))
        with self.assertRaisesRegex(ValueError, 'truncated'):
            scan.bsp(BytesIO(data))
        with tempfile.TemporaryDirectory() as tmp:
            file = Path(tmp)/'pak01_dir.vpk'
            file.write_bytes(b'0'*12)
            with self.assertRaises(ValueError):
                list(scan.archive(file))

    def test_model(self):
        for version in (44, 49):
            data = bytearray(320)
            struct.pack_into('<4sI', data, 0, b'IDST', version)
            struct.pack_into('<I', data, 76, len(data))
            struct.pack_into('<4I', data, 204, 1, 220, 1, 284)
            struct.pack_into('<I', data, 220, 68)
            struct.pack_into('<I', data, 284, 296)
            data[288:292] = b'Rock'
            data[296:307] = b'models/RUG/'
            self.assertEqual(scan.model(data), {'paths': ['models/rug'], 'textures': ['rock']})
            struct.pack_into('<I', data, 204, 100)
            with self.assertRaises(ValueError):
                scan.model(data)

    def test_patch_cycle_and_dynamic_flags(self):
        parsed = scan.parse_vmt(b'Patch { include a }')
        with self.assertRaisesRegex(ValueError, 'cycle'):
            scan.resolve('a', lambda key: parsed)
        parsed = scan.parse_vmt(b'// shader\n"World" { $detail foo [$WIN32] Proxies { a { } } }')
        self.assertEqual(parsed[2], {'proxy', 'condition'})
        with self.assertRaisesRegex(ValueError, 'closing'):
            scan.parse_vmt(b'bad { $detail foo')

    def test_literal_and_alias(self):
        source = '''DECLARE_STATIC_PIXEL_SHADER( alpha_ps20b );
        SET_STATIC_PIXEL_SHADER_COMBO( LIGHT, true );
        SET_STATIC_PIXEL_SHADER_COMBO( FOG, hasFog( x, 1 ) );
        SET_STATIC_PIXEL_SHADER( alpha_ps20b );
        // SET_STATIC_PIXEL_SHADER_COMBO( LIGHT, false );
        DECLARE_DYNAMIC_PIXEL_SHADER( alpha_ps20b );
        SET_DYNAMIC_PIXEL_SHADER_COMBO( SKIN, 0 );
        SET_DYNAMIC_PIXEL_SHADER( alpha_ps20b );'''
        dims = dict(LIGHT=dict(kind='static', maximum=1, weight=2),
                    FOG=dict(kind='static', maximum=1, weight=4),
                    SKIN=dict(kind='dynamic', maximum=1, weight=1))
        sites = list(combo.choices(source, 'file.cpp'))
        self.assertEqual(len(sites), 2)
        groups = {0: [0, 1], 2: [0, 1]}
        aliases = {4: 0, 6: 2}
        self.assertEqual(list(combo.selected(groups, aliases, dims, sites)), [(2, 0), (6, 0)])
        sites[0]['conditional'] = True
        self.assertEqual(len(list(combo.selected(groups, aliases, dims, sites))), 4)
        self.assertEqual(len(list(combo.selected(groups, aliases, dims, []))), 8)


if __name__ == '__main__':
    unittest.main()
