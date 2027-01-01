"""Run with Blender in background to inspect a locally supplied vehicle file.

blender --background --factory-startup --disable-autoexec --python-exit-code 1 \
  --python tools/inspect_vehicle_fbx.py -- vehicle.fbx report.json
"""
import json
import sys
from pathlib import Path

import bpy
from mathutils import Vector


def main():
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    if len(args) != 2:
        raise ValueError("Expected input .fbx/.glb and output .json")
    source, output = map(Path, args)
    if not source.is_file() or source.suffix.lower() not in (".fbx", ".glb", ".gltf"):
        raise ValueError("Expected an existing FBX or glTF file")
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    if source.suffix.lower() == ".fbx":
        bpy.ops.import_scene.fbx(filepath=str(source.resolve()), use_anim=False)
    else:
        bpy.ops.import_scene.gltf(filepath=str(source.resolve()))
    bpy.context.view_layer.update()
    objects = []
    for obj in sorted(bpy.context.scene.objects, key=lambda x: x.name):
        if obj.type != "MESH":
            continue
        corners = [obj.matrix_world @ Vector(v) for v in obj.bound_box]
        obj.data.calc_loop_triangles()
        objects.append({
            "name": obj.name,
            "parent": obj.parent.name if obj.parent else None,
            "origin_blender_xyz": [round(v, 5) for v in obj.matrix_world.translation],
            "bounds_blender_xyz": {
                "min": [round(min(v[i] for v in corners), 5) for i in range(3)],
                "max": [round(max(v[i] for v in corners), 5) for i in range(3)],
            },
            "triangles": len(obj.data.loop_triangles),
            "materials": [s.material.name if s.material else None for s in obj.material_slots],
        })
    if not objects:
        raise ValueError("No mesh objects found")
    images = [{"name": i.name, "filepath": i.filepath, "packed": bool(i.packed_file)}
              for i in bpy.data.images if i.source == "FILE"]
    report = {
        "source": source.name,
        "coordinate_system": "Blender XYZ, Z up; units follow the importer",
        "mesh_objects": len(objects),
        "triangles": sum(o["triangles"] for o in objects),
        "objects": objects,
        "images": images,
    }
    output.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
    print(f"Vehicle report: {output} ({len(objects)} meshes)")


main()
