import math
import unittest
from build_extension import build, surface_detail

class DistrictMaterialTests(unittest.TestCase):
    def test_surface_maps(self):
        for kind in range(5):
            n,a=surface_detail(kind)
            self.assertTrue(n.startswith(b'\x89PNG') and a.startswith(b'\x89PNG'))
    def test_rain_geometry_and_trees(self):
        for i in range(1,10):
            mesh=build(i)
            self.assertIsNotNone(mesh.wet)
            p,n,uv=mesh.wet.parts[11]
            self.assertEqual(len(p),len(n))
            self.assertEqual(len(p)//3,len(uv)//2)
            self.assertTrue(all(abs(v-1)<1e-5 for v in n[1::3]))
            self.assertTrue(all(math.isfinite(v) for v in p))
            self.assertIn(8,mesh.parts)
if __name__=='__main__':unittest.main()
