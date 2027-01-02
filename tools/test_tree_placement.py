"""Check tree trunks and canopies against the generated building bounds."""
from pathlib import Path
import struct
import unittest

import build_extension


def near(value, expected):
    return abs(value - expected) < .001


def overlaps_2d(tree, box, margin):
    return (abs(tree[0] - box[0]) < box[3] / 2 + margin and
            abs(tree[2] - box[2]) < box[5] / 2 + margin)


class TreePlacementChecks(unittest.TestCase):
    def test_new_district_canopies_clear_buildings(self):
        for district in range(1, len(build_extension.TILES)):
            boxes = build_extension.build(district).boxes
            trunks = [b for b in boxes if near(b[3], .22) and near(b[4], 2.6) and near(b[5], .22)]
            buildings = [b for b in boxes if b[3] >= 10 and b[4] >= 4 and b[5] >= 10]
            self.assertTrue(trunks, f"No tree colliders in district {district}")
            for tree in trunks:
                for building in buildings:
                    self.assertFalse(overlaps_2d(tree, building, 1.65),
                                     f"Tree near building in district {district}: {tree}")

    def test_old_district_trees_do_not_block_garages(self):
        path = Path(__file__).resolve().parents[1] / 'app/src/main/assets/colliders.bin'
        if not path.exists():
            self.skipTest('Generate the scene first')
        data = path.read_bytes()
        boxes = list(struct.iter_unpack('<6f', data))
        trunks = [b for b in boxes if near(b[3], .55) and near(b[4], 2.5) and near(b[5], .55)]
        self.assertEqual(len(trunks), 17)
        # The garage row occupies x=12.65..47.35, z=34..42.
        garage = (30, 1.65, 38, 34.7, 3.3, 8)
        for tree in trunks:
            self.assertFalse(overlaps_2d(tree, garage, .6), f"Tree in garage: {tree}")
            for box in boxes:
                if box is tree or (near(box[3], .55) and near(box[4], 2.5) and near(box[5], .55)):
                    continue
                if box[1] + box[4] / 2 <= .7 or box[1] - box[4] / 2 >= 2.5:
                    continue
                self.assertFalse(overlaps_2d(tree, box, .4), f"Tree collides with object: {tree}, {box}")


if __name__ == '__main__':
    unittest.main()
