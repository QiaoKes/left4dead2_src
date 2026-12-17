import runpy
import unittest
from pathlib import Path

audit = runpy.run_path(str(Path(__file__).resolve().parents[2]/'scripts/behavior_audit.py'))


class BehaviorAuditTests(unittest.TestCase):
    def test_yard_requires_both_strafes(self):
        def sample(ys):
            return 'FIELD spawn=150\nYD_FIGHT\n' + ''.join(
                f'setpos -2580 {y} 1316;setang 0 0 0\n' for y in ys
            ) + 'PERF_LOAD frame=501 alive=112\nYD_END\n'
        good = [-650, -1020, -870]
        self.assertEqual(audit['yard'](sample(good*2))['status'], 'movement_only')
        self.assertEqual(audit['yard'](sample(good+[-866,-874,-870]))['status'], 'reject')

    def test_yard_uses_host_events_for_unlimited_rifle_ammo(self):
        log = ('FIELD spawn=150\nPERF_LOAD frame=1 alive=150\nYD_FIGHT\n'
               'YDWEAPON tick=10 weapon=weapon_rifle clip=50 shots=3 hits=2\n'
               + ''.join(f'setpos -2580 {y} 1316;setang 0 0 0\n' for y in [-650,-1020,-870]*2)
               + 'PERF_LOAD frame=501 alive=112\n'
               'YDWEAPON tick=250 weapon=weapon_rifle clip=50 shots=95 hits=90\nYD_END\n')
        self.assertEqual(audit['yard'](log)['shots'], 92)
        for old, new in [('shots=95','shots=3'), ('hits=90','hits=2'), ('tick=250','tick=11'),
                         ('spawn=150','spawn=1500'), ('clip=50','clip=0'),
                         ('shots=95','shots=5'), ('alive=150','alive=0')]:
            with self.assertRaises(ValueError):
                audit['yard'](log.replace(old, new))

    def test_official_requires_host_fire_and_ammo_and_movement(self):
        text = 'map : c2m1_highway\n"z_difficulty" = "Normal"\nBE_BEGIN\n'
        for t, clip in zip((0,60,90,120,150,210,270), (15,15,14,13,12,12,12)):
            text += f'BE_POINT tick={t} x={t*3} y=0 weapon=weapon_pistol clip={clip} common=0\n'
            if t in (60,90,120):
                text += f'BE_EVENT tick={t} name=fire host=1\n'
        text += 'BE_EVENT tick=137 name=leave host=1\nBE_END\n'
        self.assertEqual(audit['official'](text)['status'], 'actions_observed')
        for key, value in [('host=1','host=0'), ('clip=12','clip=15'), ('x=630','x=0'),
                           ('tick=210','tick=2130'), ('BE_END',''), ('leave','other'), ('Normal','Hard')]:
            with self.assertRaises(ValueError):
                audit['official'](text.replace(key, value))

    def test_combat_separates_host_and_team_damage(self):
        lines = ['BE_COMBAT']
        tick = 0
        for i, clip in enumerate([12,8,4,0,15]+[11,7,3,15]*3+[15]):
            lines.append(f'BE_POINT tick={tick} x={i*30} y=0 weapon=weapon_pistol clip={clip} common=9')
            if i < 16 and i%4 != 3:
                for j in range(4):
                    lines.append(f'BE_EVENT tick={tick+j*15} name=fire host=1')
            tick += 540 if i == 16 else (90 if i%4 == 3 else 60)
        lines += ['BE_EVENT tick=1650 name=teamhit byhost=0 dmg=20',
                  'BE_EVENT tick=1651 name=hurt host=1 byhost=0 class=9 dmg=5',
                  'BE_EVENT tick=1652 name=spawn class=3', 'BE_COMBAT_END']
        text = '\n'.join(lines)
        result = audit['combat'](text)
        self.assertFalse(result['hostDamageDealtObserved'])
        self.assertEqual(result['teamCommonHits'], 1)
        self.assertEqual(result['hostHurt'], [5])
        self.assertEqual(result['specialSpawns'], [3])
        self.assertTrue(audit['combat'](text.replace('teamhit byhost=0', 'hit byhost=1'))['hostDamageDealtObserved'])
        for before, after in [('clip=15','clip=3'), ('tick=15 name=fire','tick=29 name=fire'),
                              ('host=1','host=0'), ('BE_COMBAT_END','')]:
            with self.assertRaises(ValueError):
                audit['combat'](text.replace(before, after))
