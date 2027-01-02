import unittest
import numpy as np
from vehicle_variants import deform, van_deform

class VehicleShapeTests(unittest.TestCase):
    def test_running_gear_unchanged(self):
        p=np.array([[-.8,.32,-1.7],[.8,.68,1.6],[0,.72,0]])
        out,j=deform(p,.23,.12,.04)
        np.testing.assert_allclose(out,p)
        np.testing.assert_allclose(j,np.repeat(np.eye(3)[None],len(p),axis=0))
    def test_jacobian(self):
        p=np.array([[.7,1.05,1.1],[-.6,1.5,-.7]])
        _,jac=deform(p,.23,.12,.04)
        for k in range(3):
            delta=np.zeros_like(p);delta[:,k]=1e-5
            plus,_=deform(p+delta,.23,.12,.04)
            minus,_=deform(p-delta,.23,.12,.04)
            np.testing.assert_allclose((plus-minus)/2e-5,jac[:,:,k],atol=2e-5)
        self.assertTrue(np.all(np.linalg.det(jac)>0))
    def test_van(self):
        p=np.array([[-.8,.30,-1.7],[.8,.68,1.6],[.6,1.35,.8],[-.6,1.15,-.4]])
        out,jac=van_deform(p)
        np.testing.assert_allclose(out[:2],p[:2])
        self.assertGreater(out[2,1],p[2,1]+.5)
        self.assertGreater(out[2,2],p[2,2]+.8)
        self.assertTrue(np.all(np.linalg.det(jac)>0))
        for k in range(3):
            delta=np.zeros_like(p);delta[:,k]=1e-5
            plus,_=van_deform(p+delta);minus,_=van_deform(p-delta)
            np.testing.assert_allclose((plus-minus)/2e-5,jac[:,:,k],atol=2e-5)
if __name__=='__main__':unittest.main()
