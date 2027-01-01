"""Check the actual baked meshes, including every gait and transfer frame."""
import json
import mmap
from pathlib import Path
import re
import struct
import unittest

import numpy as np


class DeformationChecks(unittest.TestCase):
    def test_baked_edges_do_not_stretch(self):
        path = Path(__file__).resolve().parents[1] / 'app/src/main/assets/district0.glb'
        if not path.exists():
            self.skipTest('Generate the scene first')
        with path.open('rb') as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as data:
            size = struct.unpack_from('<I', data, 12)[0]
            scene = json.loads(data[20:20+size])
            nodes = {n.get('name'): n for n in scene['nodes']}
            def values(index):
                a = scene['accessors'][index]
                v = scene['bufferViews'][a['bufferView']]
                dtype = {5126:'<f4', 5121:'u1', 5123:'<u2', 5125:'<u4'}[a['componentType']]
                count = {'SCALAR':1, 'VEC3':3}[a['type']]
                step = np.dtype(dtype).itemsize
                offset = 28+size+v.get('byteOffset', 0)+a.get('byteOffset', 0)
                return np.ndarray((a['count'], count), dtype=dtype, buffer=data,
                                  offset=offset, strides=(v.get('byteStride', step*count), step)).copy()
            def first_part(name):
                def find(node):
                    if 'mesh' in node:
                        return scene['meshes'][node['mesh']]['primitives'][0]
                    for child in node.get('children', []):
                        result = find(scene['nodes'][child])
                        if result is not None:
                            return result
                return find(nodes[name])
            for actor in ('PlayerRoot', 'PlayerOfficer', 'OfficerWalk', 'CityOfficer',
                          'CityPerson0', 'NPC0', 'NPC1', 'NPC2', 'NPC3'):
                idle = first_part(actor+'_Idle')
                rest = values(idle['attributes']['POSITION'])
                tri = values(idle['indices']).reshape(-1, 3)
                edges = np.concatenate((tri[:, [0,1]], tri[:, [1,2]], tri[:, [2,0]]))
                length = np.linalg.norm(rest[edges[:,0]]-rest[edges[:,1]], axis=1)
                valid = length > .005
                poses = [name for name in nodes if name and
                         re.fullmatch(re.escape(actor)+r'_(Walk|Run|Sprint|Board|Jump)(Mid)?\d+', name)]
                self.assertGreaterEqual(len(poses), 24, actor)
                for name in poses:
                    part = first_part(name)
                    posed = values(part['attributes']['POSITION'])
                    self.assertEqual(len(posed), len(rest), name)
                    self.assertTrue(np.isfinite(posed).all(), name)
                    new_length = np.linalg.norm(posed[edges[:,0]]-posed[edges[:,1]], axis=1)
                    severe = valid & (new_length > 3.5*length) & (new_length-length > .035)
                    self.assertFalse(severe.any(), f'{name}: stretched surface edges')


if __name__ == '__main__':
    unittest.main()
