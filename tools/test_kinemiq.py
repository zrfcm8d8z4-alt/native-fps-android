"""Validate the licensed motion source and the generated character poses."""
import json
from pathlib import Path
import struct
import unittest
import zipfile

import numpy as np
from kinemiq_bake import BONES, motion_poses

ROOT = Path(__file__).resolve().parents[1]


class MotionChecks(unittest.TestCase):
    def test_source_and_rotations(self):
        with zipfile.ZipFile(ROOT / 'tools/assets/kinemiq.zip') as archive:
            self.assertIn('CC0', archive.read('README.txt').decode())
            poses = motion_poses(archive)
        self.assertEqual(len(BONES), 22)
        self.assertEqual(len(poses), 34)
        for name, (rotations, height) in poses.items():
            self.assertTrue(np.isfinite(height), name)
            for rotation in rotations:
                np.testing.assert_allclose(rotation.T @ rotation, np.eye(3), atol=1e-5)
                self.assertGreater(np.linalg.det(rotation), .999, name)
        self.assertGreater(np.linalg.norm(poses['Walk0'][0][10] - poses['Walk4'][0][10]), .1)

    def test_scene_slots(self):
        path = ROOT / 'app/src/main/assets/district0.glb'
        if not path.exists():
            self.skipTest('Generate the scene first')
        with path.open('rb') as f:
            header = f.read(20)
            size = struct.unpack_from('<I', header, 12)[0]
            scene = json.loads(f.read(size))
        names = {node.get('name') for node in scene['nodes']}
        for actor in ['PlayerRoot', 'PlayerOfficer']:
            for kind, count in [('Run', 8), ('Sprint', 8), ('Jump', 3), ('Board', 3)]:
                for i in range(count):
                    self.assertIn(f'{actor}_{kind}{i}', names)
        for actor in ['NPC0', 'NPC1', 'NPC2', 'NPC3', 'OfficerWalk', 'CityOfficer']:
            for i in range(8):
                self.assertIn(f'{actor}_Run{i}', names)


if __name__ == '__main__':
    unittest.main()
