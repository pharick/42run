"""Import every OBJ into real Blender, run mesh validation, report problems, render a turntable sheet."""

import glob
import os

import bpy  # pyright: ignore[reportMissingModuleSource]  (the `blender` group; CI has stubs only)

import bmesh  # pyright: ignore[reportMissingModuleSource]  (registered by bpy)

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "assets")


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def import_obj(path):
    before = set(bpy.data.objects)
    bpy.ops.wm.obj_import(filepath=path, forward_axis="NEGATIVE_Z", up_axis="Y")
    return [o for o in bpy.data.objects if o not in before and o.type == "MESH"]


reset()
report = {}
for path in sorted(glob.glob(os.path.join(OUT, "models", "*.obj"))):
    name = os.path.basename(path)[:-4]
    objs = import_obj(path)
    o = objs[0]
    me = o.data
    assert isinstance(me, bpy.types.Mesh)
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.verts.ensure_lookup_table()
    bm.faces.ensure_lookup_table()
    # checks
    bad_faces = [f for f in bm.faces if f.calc_area() < 1e-9]
    nonflat = 0
    loose_verts = [v for v in bm.verts if not v.link_faces]
    # winding consistency: compare face normal (from geometry) to the imported custom normals
    flipped = 0
    for f in bm.faces:
        for l in f.loops:
            cn = me.corner_normals[l.index].vector if hasattr(me, "corner_normals") else None
            if cn is not None and f.normal.dot(cn) < 0.5:
                flipped += 1
                break
    # does the object's validate() need to fix anything?
    invalid = me.validate(verbose=False)
    dims = tuple(round(d, 3) for d in o.dimensions)
    uv = me.uv_layers.active
    uv_out = 0
    if uv:
        for d in uv.data:
            if not (0 <= d.uv.x <= 1 and 0 <= d.uv.y <= 1):
                uv_out += 1
    report[name] = dict(
        verts=len(bm.verts),
        faces=len(bm.faces),
        degenerate=len(bad_faces),
        loose=len(loose_verts),
        flipped=flipped,
        invalid=bool(invalid),
        uv_out_of_range=uv_out,
        dims=dims,
        has_uv=bool(uv),
    )
    bm.free()
    for ob in objs:
        bpy.data.objects.remove(ob)
probs = {
    k: v
    for k, v in report.items()
    if v["degenerate"]
    or v["loose"]
    or v["flipped"]
    or v["invalid"]
    or v["uv_out_of_range"]
    or not v["has_uv"]
}
for k, v in report.items():
    print(
        f"{k:14s} v={v['verts']:4d} f={v['faces']:4d} dims={v['dims']}  "
        + ("OK" if k not in probs else f"PROBLEM {v}")
    )
print("\nproblem assets:", len(probs))
