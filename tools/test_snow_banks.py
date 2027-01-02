import math
import unittest
from snow_banks import bank_triangles


class SnowBankTests(unittest.TestCase):
    def test_grounded_smooth_mesh(self):
        cx, cz, base = 6.92, 12, .127
        outline = [(cx + .3*math.cos(i*math.tau/10), cz + 1.4*math.sin(i*math.tau/10))
                   for i in range(10)]
        triangles = list(bank_triangles(cx, cz, outline, base, .12))
        self.assertEqual(len(triangles), 50)
        edge = 0
        for triangle in triangles:
            a, b, c = [v[0] for v in triangle]
            up = (b[2]-a[2])*(c[0]-a[0]) - (b[0]-a[0])*(c[2]-a[2])
            self.assertGreater(up, 0)
            for position, normal in triangle:
                self.assertGreaterEqual(position[1], base-1e-8)
                self.assertLessEqual(position[1], base+.12+1e-8)
                self.assertAlmostEqual(sum(x*x for x in normal), 1)
                if abs(position[1]-base)<1e-8:
                    self.assertAlmostEqual(normal[1], 1)
                    edge += 1
        self.assertGreater(edge, 0)

    def test_invalid_outline(self):
        self.assertEqual(list(bank_triangles(0, 0, [], 0, .1)), [])


if __name__ == "__main__":
    unittest.main()
