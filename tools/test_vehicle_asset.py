import copy
import unittest
from pathlib import Path

from check_vehicle_asset import inspect, load_glb


class VehicleAssetChecks(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.scene = load_glb(Path(__file__).parent / "assets/sedan.glb.gz")

    def test_existing_sedan_matches_contract(self):
        report = inspect(self.scene)
        self.assertEqual(report["errors"], [])
        self.assertGreater(report["triangles"], 0)

    def test_missing_door_is_reported(self):
        scene = copy.deepcopy(self.scene)
        door = next(n for n in scene["nodes"] if n.get("name") == "door_FL")
        door["name"] = "joined_door"
        self.assertIn("Expected exactly one node: door_FL", inspect(scene)["errors"])

    def test_detached_wheel_is_reported(self):
        scene = copy.deepcopy(self.scene)
        steer = next(n for n in scene["nodes"] if n.get("name") == "steer_FL")
        steer["children"].remove(next(i for i, n in enumerate(scene["nodes"])
                                      if n.get("name") == "wheel_FL"))
        self.assertIn("Expected exactly one node: wheel_FL", inspect(scene)["errors"])

    def test_polo_taxi_articulation(self):
        scene = load_glb(Path(__file__).parent / "assets/polo_taxi.glb.gz")
        self.assertEqual(inspect(scene)["errors"], [])
        nodes = scene["nodes"]
        by_name = {n.get("name"): i for i, n in enumerate(nodes)}
        for side in ("FL", "FR", "RL", "RR"):
            door = nodes[by_name["door_" + side]]
            for part in ("door_" + side + "_body", "taxi_checks_" + side):
                self.assertIn(by_name[part], door["children"])
        for part in ("boot", "bonnet", "steering_wheel"):
            self.assertTrue(nodes[by_name[part]].get("children"), part)
        for part in ("taxi_roof_sign", "taxi_mount", "glass_windshield", "glass_rear"):
            self.assertIn(part, by_name)


if __name__ == "__main__":
    unittest.main()
