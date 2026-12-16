import hashlib
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[2]/'scripts'))
import material_temporal as temporal


def dds(fmt, data):
    header = bytearray(148)
    struct.pack_into('<4sIIII', header, 0, b'DDS ', 124, 0, *data.shape[:2])
    header[84:88] = b'DX10'
    struct.pack_into('<5I', header, 128, fmt, 3, 0, 1, 0)
    return bytes(header)+data.tobytes()


class MaterialTemporal(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.report = dict(material='floor', shader='flashlight_ps30', events=[])

    def event(self, frame, brightness, depth=5, event=1):
        directory = self.root/f'{frame}-{event}'
        directory.mkdir()
        shadow = dds(54, np.array([[65535-frame, 65535]], '<u2'))
        (directory/'input-t7.dds').write_bytes(shadow)
        meta = dict(name='_rt_shadowdepthtexture_0', size=[2, 1], sha256=hashlib.sha256(shadow).hexdigest())
        for stage in ('before', 'after'):
            color = np.zeros((1, 2, 4), dtype=np.uint8)
            if stage == 'after':
                color[0, 0, :3] = brightness
            (directory/f'{stage}-color0.dds').write_bytes(dds(87, color))
            (directory/f'{stage}-depth.dds').write_bytes(dds(45, np.array([[depth, 4]], '<u4')))
        self.report['events'].append(dict(frame=frame, event=event, draw=event,
                                          ps=[self.report['shader'], 0, 0], inputs={'7': meta},
                                          changed=dict(rgb=int(brightness != 0), depth=0, stencil=0)))

    def analyze(self):
        (self.root/'report.json').write_text(json.dumps(self.report), 'utf8')
        return temporal.analyze(self.root)

    def test_shadow_export_and_pulse(self):
        for frame, value in enumerate((20, 51, 20)):
            self.event(frame, value)
        result = self.analyze()
        self.assertEqual(result['frames'][1]['shadowRanges'], {'7': [65534, 65535]})
        self.assertEqual(result['transitions'][0]['inputs']['7']['changed'], 1)
        self.assertEqual(result['pulses'][0]['peakXY'], [0, 0])
        self.assertEqual(result['pulses'][0]['pulsePixels'], 1)

    def test_exclude_depth_motion_from_stable_pulses(self):
        for frame, value in enumerate((20, 50, 20)):
            self.event(frame, value, depth=10+frame)
        result = self.analyze()['pulses'][0]
        self.assertEqual(result['screenPulses'], 1)
        self.assertEqual(result['pulsePixels'], 0)
        self.assertIsNone(result['peakXY'])

    def test_distinguish_dropped_coverage_and_depth_order(self):
        self.event(2, 16)
        self.event(3, 0, depth=2)
        self.event(4, 16)
        result = self.analyze()
        self.assertEqual(result['transitions'][0]['lostWithCloserDepth'], 1)
        self.assertEqual(result['transitions'][1]['gainedBehindPreviousDepth'], 1)
        self.assertIsNone(result['frames'][1]['meanLumaDelta'])
        self.assertEqual(result['pulses'][0]['droppedPixels'], 0)

    def test_union_of_draws_and_missing_frame(self):
        self.event(2, 5)
        self.event(2, 3, event=2)
        self.event(3, 8)
        result = self.analyze()
        self.assertEqual(result['frames'][0]['activePixels'], 1)
        self.assertEqual(result['transitions'][0]['meanLumaDrift'], 0)
        self.event(5, 8)
        with self.assertRaisesRegex(ValueError, 'order'):
            self.analyze()

    def test_reject_tampered_inputs_and_attachment_counts(self):
        self.event(0, 2)
        self.event(1, 4)
        self.report['events'][0]['changed']['depth'] = 1
        with self.assertRaisesRegex(ValueError, 'counts'):
            self.analyze()
        self.report['events'][0]['changed']['depth'] = 0
        (self.root/'1-1/input-t7.dds').write_bytes(b'bad')
        with self.assertRaisesRegex(ValueError, 'digest'):
            self.analyze()

    def test_bgra_swizzle_and_shadow_dimensions(self):
        color = self.root/'color.dds'
        color.write_bytes(dds(87, np.array([[[1, 2, 3, 4]]], np.uint8)))
        self.assertEqual(temporal.rgb(color).tolist(), [[[3, 2, 1]]])
        with self.assertRaisesRegex(ValueError, 'D16'):
            temporal.shadow_codes(dds(54, np.array([[1, 2]], '<u2')), [1, 2])

    def test_camera_reprojection_tracks_translated_surface_and_rejects_occlusion(self):
        def plane(offset):
            transform = np.eye(4)
            transform[0, 3] = offset * 2/8
            image = np.zeros((4, 8), np.float32)
            image[1, 3+offset] = 20
            return dict(mask=np.ones((4, 8), bool), response=image, projection=transform,
                        z1=np.full((4, 8), 700, np.uint32))

        a, b, c = plane(-1), plane(0), plane(1)
        self.assertEqual(temporal.aligned_pulse(a, b, c, 8)['pulsePixels'], 0)
        b['response'][1, 3] = 40
        self.assertEqual(temporal.aligned_pulse(a, b, c, 8)['peakXY'], [3, 1])
        a['z1'][:] = 50
        result = temporal.aligned_pulse(a, b, c, 8)
        self.assertEqual(result['shared'], 0)
        self.assertGreater(result['previous']['behind'], 0)
        self.assertEqual(result['pulsePixels'], 0)

    def test_require_trace_matching_every_draw(self):
        self.event(8, 40)
        trace = self.root/'events.jsonl'
        transforms = np.vstack([np.zeros((4,4)), np.eye(4), np.eye(4)])
        row = dict(api='dx11', frame=8, draw=1, material='floor', ps=['flashlight_ps30', 0, 0],
                   viewport=[0, 0, 2, 1], vc=transforms.astype('<f4').tobytes().hex())
        trace.write_text(json.dumps(row), 'utf8')
        self.assertEqual(temporal.projections(trace, self.report)[8][1], [2, 1])
        self.event(9, 42)
        with self.assertRaisesRegex(ValueError, 'missing projection'):
            temporal.projections(trace, self.report)
