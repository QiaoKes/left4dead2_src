import runpy
import unittest
from pathlib import Path

stacks = runpy.run_path(str(Path(__file__).resolve().parents[2]/'scripts/stacks.py'))


class StackWindows(unittest.TestCase):
    def test_yard_excludes_spawn_and_stationary_frames(self):
        marks = dict(YD_MOVE=10, YD_TURN=30, YD_FIGHT=1000, YD_END=1020)
        rows = [dict(qpc=t, frame=i, phase='1' if i < 4 else '2', tick=i)
                for i, t in enumerate([0, 10, 20, 30, 40, 1000, 1010, 1020])]
        spans, slow = stacks['yard_intervals'](rows, marks)
        self.assertEqual(spans, [(10, 20, 1, True), (1000, 1010, 2, True)])
        self.assertEqual(slow, {1000})

    def test_no_cross_phase_or_missing_frames(self):
        rows = [dict(qpc=t,frame=f,phase=p,tick=k) for t,f,p,k in [
            (1,1,1,0), (3,2,1,0), (100,3,2,1), (103,4,2,1),
            (110,5,2,2), (125,7,2,3)]]
        spans, slow = stacks['windows'](rows)
        self.assertEqual(spans, [(1,3,1,False),(100,103,2,False),(103,110,2,True)])
        self.assertEqual(slow,{103})

    def test_slow_set_rounds_up(self):
        rows = [dict(qpc=i*i,frame=i,phase=2,tick=i) for i in range(102)]
        self.assertEqual(stacks['windows'](rows)[1], {99**2,100**2})
