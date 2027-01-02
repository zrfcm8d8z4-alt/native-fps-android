import unittest
from build_extension import Mesh,stop_sign
class StopSignTests(unittest.TestCase):
    def test_face_and_post(self):
        for dx,dz in ((1,0),(-1,0),(0,1),(0,-1)):
            m=Mesh();stop_sign(m,0,0,dx,dz)
            self.assertEqual(len(m.boxes),1)
            x,y,z,w,h,d=m.boxes[0]
            self.assertAlmostEqual(x,dx*14+dz*7.3)
            self.assertAlmostEqual(z,dz*14-dx*7.3)
            self.assertEqual(len(m.parts[14][0])%9,0)
            self.assertGreater(len(m.parts[15][0]),0)
if __name__=='__main__':unittest.main()
