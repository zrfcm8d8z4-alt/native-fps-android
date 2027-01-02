"""Add independent district actors using the existing baked character meshes."""

def add_district_pedestrians(g, node, clone, contact_mesh):
    lookup = {n.get('name'): i for i, n in enumerate(g['nodes'])}
    for i in range(36):
        root = 'DistrictPed' + str(i)
        source = 'CityPerson' + str(i % 6)
        frames = []
        for j in range(9):
            suffix = 'Idle' if j == 8 else 'Walk' + str(j)
            old = ('OfficerWalk_' if i % 5 == 2 else source + '_') + suffix
            if old not in lookup:
                raise ValueError('Missing baked pedestrian pose: ' + old)
            index = clone(lookup[old], old, root + '_' + suffix)
            g['nodes'][index]['translation'] = [0, 0 if j == 8 else -100, 0]
            frames.append(index)
        node(root, children=frames, scene=True)
        node('ContactDistrict' + str(i), contact_mesh, translation=(0, -100, 0), scene=True)
