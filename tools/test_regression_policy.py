import json
from pathlib import Path
import unittest

from run_impact_checks import MATRIX, select_checks, validate


class RegressionPolicyTests(unittest.TestCase):
    def setUp(self):
        self.matrix = json.loads(MATRIX.read_text(encoding="utf-8"))

    def test_manifest_and_sources(self):
        validate(self.matrix)

    def test_taxi_changes_include_related_systems(self):
        selected = set(select_checks(self.matrix, ["app/src/main/cpp/taxi.hpp"]))
        self.assertTrue({"save", "controls", "menu", "taxi", "people", "traffic"} <= selected)
        self.assertNotIn("sun", selected)

    def test_central_and_unknown_changes_run_everything(self):
        all_checks = list(self.matrix["checks"])
        for path in ["app/src/main/cpp/game.cpp", "app/src/main/cpp/new_system.hpp",
                     ".github/workflows/android.yml"]:
            self.assertEqual(select_checks(self.matrix, [path]), all_checks)
        self.assertEqual(select_checks(self.matrix, None), all_checks)

    def test_documentation_runs_baseline(self):
        self.assertEqual(set(select_checks(self.matrix, ["docs/notes.md"])),
                         set(self.matrix["always"]))

    def test_graphics_and_animation_dependencies(self):
        selected = set(select_checks(self.matrix, ["tools/kinemiq_bake.py", "tools/material_detail.py"]))
        self.assertTrue({"kinemiq", "animation", "deform", "skin", "sun", "materials"} <= selected)


if __name__ == "__main__":
    unittest.main()
