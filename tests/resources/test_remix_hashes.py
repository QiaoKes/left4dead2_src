"""Offline regression checks for remix-hashes.py and its versioned inventory."""
import csv
import hashlib
import runpy
import unittest
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SCAN = runpy.run_path(str(ROOT / 'scripts/remix-hashes.py'))


def table(name):
    with (ROOT / 'docs' / ('remix-'+name+'.csv')).open(encoding='utf-8', newline='') as f:
        return list(csv.DictReader(f))


class AlignmentTests(unittest.TestCase):
    def test_water(self):
        self.assertEqual(SCAN['water_hash']('liquids/water_c5m1_flow'), '00000000218A488A')
        self.assertEqual(SCAN['water_hash']('sewage/urban_sewagewater01'), '00000000C4B8C24D')

    def test_direct_references(self):
        text = r'''{ "$BaseTexture" foo\bar.vtf // $basetexture "ignored"
          $flowmap "liquids/flow"
          "$BaseTexture2" "concrete/second" }'''
        self.assertEqual(list(SCAN['texture_refs'](text)), [
            ('$basetexture', 'materials/foo/bar.vtf'), ('$flowmap', 'materials/liquids/flow.vtf'),
            ('$basetexture2', 'materials/concrete/second.vtf')])

    def test_prim_scope(self):
        item = SCAN['layer_data']('nested/a.usda', '''over "mat_717B3F9174312EB4"
{
    asset inputs:diffuse_texture = @../a.dds@
}
def Material "bag"
{
    asset inputs:diffuse_texture = @b.dds@
}''')
        self.assertEqual([(r['target'], r['hash']) for r in item['refs']],
                         [('a.dds', '717B3F9174312EB4'), ('nested/b.dds', '')])

    def test_bad_dds(self):
        data = bytes(148)
        blob = hashlib.sha1(b'blob 148\0'+data).hexdigest()
        with self.assertRaisesRegex(ValueError, 'header'):
            SCAN['inspect_dds'](data, blob)

    def test_snapshot(self):
        rows = table('identities')
        ids = {r['hash']: r for r in rows}
        self.assertEqual((len(rows), len(ids)), (86, 86))
        self.assertEqual(Counter((r['method'], r['mip']) for r in rows),
                         {('xxh3_64', '0'): 73, ('xxh3_64', '1'): 6, ('fnv1a32', ''): 7})
        self.assertEqual(ids['717B3F9174312EB4']['stock'], 'materials/concrete/concrete_floor_10.vtf')
        water = {r['stock'] for r in rows if r['method'] == 'fnv1a32'}
        for row in rows:
            if row['stock'] in water:
                self.assertEqual(SCAN['water_hash'](row['stock'][10:-4]), row['hash'])
            else:
                self.assertTrue(row['directBaseVMT'] or row['otherDirectVMT'])
        flows = {s.split('=', 1)[1] for r in rows for s in r['otherDirectVMT'].split('|')
                 if s.startswith('$flowmap=')}
        self.assertTrue(water <= flows)
        layers = table('layers')
        self.assertEqual((len(layers), sum(int(r['lights']) for r in layers),
                          sum(int(r['meshes']) for r in layers)), (27, 18, 5))
        refs = table('dds')
        dds = {r['dds']: r['dxgi'] for r in refs}
        self.assertEqual((len(refs), len(dds)), (136, 111))
        self.assertEqual(Counter(dds.values()), {'80': 38, '83': 40, '98': 33})
        params = {(r['layer'], r['line'], r['hash'], r['input']) for r in table('inputs')}
        self.assertEqual(len(params), 466)
        for r in refs:
            self.assertIn((r['layer'], r['line'], r['hash'], r['input']), params)


if __name__ == '__main__':
    unittest.main()
