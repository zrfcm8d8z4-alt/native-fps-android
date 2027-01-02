"""Smooth, grounded snow geometry for the pavement scene."""
import math


def bank_triangles(cx, cz, outline, base, height):
    """Yield positions and smooth normals for three rings of a shallow mound."""
    count = len(outline)
    if count < 3 or height <= 0:
        return

    def vertex(index, radius):
        x, z = outline[index % count]
        dx, dz = x - cx, z - cz
        length = math.hypot(dx, dz) or 1
        # A smooth profile reaches the pavement with a horizontal tangent.
        y = base + height * (1 - radius * radius) ** 2
        slope = 4 * height * radius * (1 - radius * radius) / length
        normal = (slope * dx / length, 1, slope * dz / length)
        norm = math.sqrt(sum(v * v for v in normal))
        return (cx + radius * dx, y, cz + radius * dz), tuple(v / norm for v in normal)

    center = ((cx, base + height, cz), (0, 1, 0))
    for i in range(count):
        yield (center, vertex(i + 1, 1 / 3), vertex(i, 1 / 3))
    for inner, outer in ((1 / 3, 2 / 3), (2 / 3, 1)):
        for i in range(count):
            a, b = vertex(i, inner), vertex(i + 1, inner)
            c, d = vertex(i + 1, outer), vertex(i, outer)
            yield (a, b, c)
            yield (a, c, d)
