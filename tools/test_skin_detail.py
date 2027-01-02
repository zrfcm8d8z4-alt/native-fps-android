import unittest
import numpy as np
from kinemiq_bake import (quaternion, dual_quaternions, blend_dual, transform_dual,
                           rotate_vectors, rotation_x, articulate, BONES, stretch_constraints, limit_stretch)
from material_detail import detail_maps

class SkinTests(unittest.TestCase):
    def test_rigid_transform(self):
        r=rotation_x(.9);t=np.array([.3,-.4,.8])
        q,d=dual_quaternions([r],[t])
        p=np.array([[.2,1.1,-.4],[2.,0,1.]])
        a,b=blend_dual(np.ones((2,1)),q,d)
        np.testing.assert_allclose(transform_dual(a,b,p),p@r.T+t,atol=1e-8)
        np.testing.assert_allclose(rotate_vectors(a,p),p@r.T,atol=1e-8)
    def test_joint_keeps_volume(self):
        q,d=dual_quaternions([rotation_x(-1.1),rotation_x(1.1)],np.zeros((2,3)))
        a,b=blend_dual(np.array([[.5,.5]]),q,d)
        v=transform_dual(a,b,np.array([[0,1.,0]]))
        self.assertAlmostEqual(float(np.linalg.norm(v)),1,places=7)
    def test_gait_rotations(self):
        for kind in ('Walk','Run','Sprint','Board','Jump'):
            for phase in np.linspace(0,1,17):
                rot,dy=articulate(np.repeat(np.eye(3)[None,:,:],len(BONES),axis=0),0.,kind,phase)
                self.assertTrue(np.isfinite(rot).all() and np.isfinite(dy))
                np.testing.assert_allclose(np.linalg.det(rot),1.,atol=1e-6)
    def test_stretch_projection_welds_seams(self):
        p=np.array([[0.,0,0],[.1,0,0],[0,.1,0],[0,0,0]])
        c=stretch_constraints(p,[[0,1,2],[3,1,2]])
        moved=p.copy();moved[1]+=[1.,0,0]
        out=limit_stretch(moved,c)
        np.testing.assert_allclose(out[0],out[3])
        self.assertLess(np.linalg.norm(out[0]-out[1]),.32)
    def test_surface_maps(self):
        for kind in ('fabric','skin','rubber','paint'):
            n,a=detail_maps(kind,64)
            self.assertTrue(n.startswith(b'\x89PNG') and a.startswith(b'\x89PNG'))
            self.assertEqual((n,a),detail_maps(kind,64))

if __name__=='__main__':unittest.main()
