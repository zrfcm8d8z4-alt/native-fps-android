"""Validate the licensed motion source and the generated character poses."""
import json
from pathlib import Path
import struct
import unittest
import zipfile

import numpy as np
from kinemiq_bake import BONES, align, solve_chain, bone_weights, motion_poses, passenger_sit_pose, guard_rifle_pose

ROOT = Path(__file__).resolve().parents[1]


class MotionChecks(unittest.TestCase):
    def test_chain_and_weights(self):
        start = np.array([-.105,.90,0])
        target = np.array([-.115,.23,-.43])
        knee, ankle = solve_chain(start, target, np.array([0.,0.,-1.]), .42, .39)
        self.assertAlmostEqual(np.linalg.norm(knee-start), .42, places=5)
        self.assertAlmostEqual(np.linalg.norm(ankle-knee), .39, places=5)
        self.assertLess(knee[2], (start[2]+ankle[2])/2)
        r = align([0,-1,0], [0,1,0])
        np.testing.assert_allclose(r @ [0,-1,0], [0,1,0], atol=1e-6)
        points = np.array([[.25,.84,-.25], [0,.84,0], [-.25,.84,-.25]])
        weights = bone_weights(points)
        np.testing.assert_allclose(weights.sum(axis=1), 1)
        for row, side in [(0,'r'),(2,'l')]:
            hand = sum(weights[row,i] for i,b in enumerate(BONES)
                       if b[0] in ('hand_'+side,'fingers_'+side,'thumb_'+side))
            leg = sum(weights[row,i] for i,b in enumerate(BONES)
                      if b[0].startswith(('thigh_','calf_','foot_','ball_')))
            self.assertGreater(hand, leg)

    def test_source_and_rotations(self):
        with zipfile.ZipFile(ROOT / 'tools/assets/kinemiq.zip') as archive:
            self.assertIn('CC0', archive.read('README.txt').decode())
            poses = motion_poses(archive)
        self.assertEqual(len(BONES), 26)
        self.assertEqual(len(poses), 67)
        for name, (rotations, height) in poses.items():
            self.assertTrue(np.isfinite(height), name)
            for rotation in rotations:
                np.testing.assert_allclose(rotation.T @ rotation, np.eye(3), atol=1e-5)
                self.assertGreater(np.linalg.det(rotation), .999, name)
        self.assertGreater(np.linalg.norm(poses['Walk0'][0][10] - poses['Walk4'][0][10]), .1)

    def test_passenger_and_guard_hands_have_distinct_reachable_targets(self):
        with zipfile.ZipFile(ROOT / 'tools/assets/kinemiq.zip') as archive:
            poses = motion_poses(archive)
        pivots = np.array([b[2] for b in BONES])
        names = {b[0]: i for i, b in enumerate(BONES)}
        def wrists(pose):
            rotations, height = pose
            moved = pivots.copy()
            moved[0, 1] += height
            for i in range(1, len(BONES)):
                parent = BONES[i][1]
                moved[i] = moved[parent] + rotations[parent] @ (pivots[i] - pivots[parent])
            return moved[names['hand_l']], moved[names['hand_r']]
        passenger = wrists(passenger_sit_pose(poses['Board11']))
        driver = wrists(poses['Board11'])
        self.assertGreater(np.linalg.norm(passenger[0] - driver[0]), .15)
        self.assertGreater(np.linalg.norm(passenger[1] - driver[1]), .15)
        guard = wrists(guard_rifle_pose((np.repeat(np.eye(3)[None,:,:], len(BONES), axis=0), 0.)))
        np.testing.assert_allclose(guard[0], [-.001, 1.16, -.344], atol=.02)
        np.testing.assert_allclose(guard[1], [.054, 1.12, -.228], atol=.02)

    def test_scene_slots(self):
        path = ROOT / 'app/src/main/assets/district0.glb'
        if not path.exists():
            self.skipTest('Generate the scene first')
        with path.open('rb') as f:
            header = f.read(20)
            size = struct.unpack_from('<I', header, 12)[0]
            scene = json.loads(f.read(size))
        names = {node.get('name') for node in scene['nodes']}
        self.assertIn('PassengerPlayer', names)
        self.assertIn('PassengerOfficer', names)
        for i in range(8):
            self.assertIn('ExitPassengerSeat'+str(i), names)
        by_name = {node.get('name'): node for node in scene['nodes']}
        def position_accessor(label):
            def first_mesh(node):
                if 'mesh' in node:
                    return scene['meshes'][node['mesh']]['primitives'][0]['attributes']['POSITION']
                for child in node.get('children', []):
                    found = first_mesh(scene['nodes'][child])
                    if found is not None:
                        return found
                return None
            return first_mesh(by_name[label])
        for passenger, driver in [('PassengerPlayer','SeatedPlayer'),
                                  ('PassengerOfficer','SeatedOfficer'),
                                  ('ExitPassengerSeat5','ExitSeat5')]:
            self.assertIsNotNone(position_accessor(passenger))
            self.assertNotEqual(position_accessor(passenger), position_accessor(driver))
        for actor in ['PlayerRoot', 'PlayerOfficer']:
            for kind, count in [('Run', 8), ('Sprint', 8), ('Jump', 3), ('Board', 12), ('WalkMid',8), ('RunMid',8), ('SprintMid',8)]:
                for i in range(count):
                    self.assertIn(f'{actor}_{kind}{i}', names)
        for actor in ['NPC0', 'NPC1', 'NPC2', 'NPC3', 'OfficerWalk', 'CityOfficer']:
            for i in range(8):
                self.assertIn(f'{actor}_Run{i}', names)


if __name__ == '__main__':
    unittest.main()
