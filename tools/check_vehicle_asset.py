#!/usr/bin/env python3
"""Check a static vehicle GLB against the scene generator's sedan contract."""
import argparse
import gzip
import itertools
import json
import math
import struct
from pathlib import Path

from split_scene import IDENT, local, mul, point


def load_glb(path):
    path = Path(path)
    data = gzip.decompress(path.read_bytes()) if path.suffix == ".gz" else path.read_bytes()
    if len(data) < 20:
        raise ValueError("Truncated GLB")
    magic, version, size = struct.unpack_from("<4sII", data)
    length, kind = struct.unpack_from("<I4s", data, 12)
    if magic != b"glTF" or version != 2 or size != len(data) or kind != b"JSON" or 20 + length > size:
        raise ValueError("Expected a complete glTF 2.0 binary")
    return json.loads(data[20:20 + length])


def inspect(scene):
    nodes = scene.get("nodes", [])
    meshes = scene.get("meshes", [])
    accessors = scene.get("accessors", [])
    names = {}
    errors = []
    warnings = []
    bounds = []
    seen = set()
    triangles = 0

    def visit(index, parent):
        nonlocal triangles
        if index in seen:
            raise ValueError("A node is referenced more than once")
        seen.add(index)
        node = nodes[index]
        name = node.get("name", "")
        names.setdefault(name, []).append(index)
        transform = mul(parent, local(node))
        if "skin" in node:
            errors.append("Skinned node: " + name)
        if "mesh" in node:
            for primitive in meshes[node["mesh"]]["primitives"]:
                if primitive.get("mode", 4) != 4:
                    errors.append("Non-triangle primitive: " + name)
                position = accessors[primitive["attributes"]["POSITION"]]
                count = accessors[primitive["indices"]]["count"] if "indices" in primitive else position["count"]
                triangles += count // 3
                if "min" not in position or "max" not in position:
                    errors.append("Missing position bounds: " + name)
                else:
                    bounds.extend(point(transform, p) for p in itertools.product(
                        *zip(position["min"], position["max"])))
        for child in node.get("children", []):
            visit(child, transform)

    if scene.get("skins") or scene.get("animations"):
        errors.append("Bake animations and remove skins before importing")
    for root in scene["scenes"][scene.get("scene", 0)]["nodes"]:
        visit(root, IDENT)
    for suffix in ("FL", "FR", "RL", "RR"):
        for name in ("door_" + suffix, "door_" + suffix + "_body", "wheel_" + suffix):
            if len(names.get(name, [])) != 1:
                errors.append("Expected exactly one node: " + name)
    for name in ("steer_FL", "steer_FR", "headlamp_lens_L", "headlamp_lens_R",
                 "taillamp_lens_L", "taillamp_lens_R"):
        if len(names.get(name, [])) != 1:
            errors.append("Expected exactly one node: " + name)
    for suffix in ("FL", "FR", "RL", "RR"):
        door = names.get("door_" + suffix, [])
        body = names.get("door_" + suffix + "_body", [])
        if len(door) == len(body) == 1 and body[0] not in nodes[door[0]].get("children", []):
            errors.append("Door body must be a direct child of its hinge: " + suffix)
    for suffix in ("FL", "FR"):
        steer = names.get("steer_" + suffix, [])
        wheel = names.get("wheel_" + suffix, [])
        if len(steer) == len(wheel) == 1 and wheel[0] not in nodes[steer[0]].get("children", []):
            errors.append("Front wheel must be a child of its steering pivot: " + suffix)
    if not any(m.get("name") in ("paint", "paint_body") for m in scene.get("materials", [])):
        errors.append("Missing paint or paint_body material")
    if not bounds:
        errors.append("No geometry")
        dimensions = None
    else:
        low = [min(p[i] for p in bounds) for i in range(3)]
        high = [max(p[i] for p in bounds) for i in range(3)]
        dimensions = [round(high[i] - low[i], 4) for i in range(3)]
        if not all(math.isfinite(x) and x > 0 for x in dimensions):
            errors.append("Invalid dimensions")
        if abs(low[1]) > .12:
            warnings.append("Vehicle ground plane is not near Y=0")
    if triangles > 50000:
        warnings.append("Measure mobile performance and prepare lower-detail meshes")
    if scene.get("extensionsRequired"):
        errors.append("Required glTF extensions are not supported by the scene importer")
    return {"triangles": triangles, "dimensions_xyz_m": dimensions,
            "errors": errors, "warnings": warnings}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("asset", type=Path)
    args = parser.parse_args()
    try:
        report = inspect(load_glb(args.asset))
    except (ValueError, KeyError, IndexError, OSError, struct.error) as error:
        parser.exit(2, f"Invalid asset: {error}\n")
    print(json.dumps(report, indent=2, ensure_ascii=False))
    return bool(report["errors"])


if __name__ == "__main__":
    raise SystemExit(main())
