#!/usr/bin/env python3
"""
Real-Blender verification renders (needs `pip install bpy`, Blender >= 4.2 as a module).

  python3 blender_render.py sheet      -> blender_kit_sheet.png  (every asset, Workbench flat+outline)
  python3 blender_render.py chunks     -> blender_chunk_<name>.png for every prefab in out/chunks.json
  python3 blender_render.py beauty     -> blender_beauty_<name>.png  (Cycles, a couple of chunks)
  python3 blender_render.py runner     -> blender_runner_sheet.png (runner v3 poses, M4.15)
  python3 blender_render.py cat        -> blender_cat_sheet.png (kitten v2 poses, M4.16)
  python3 blender_render.py all
"""

import json
import math
import os
import sys

import bpy  # pyright: ignore[reportMissingModuleSource]  (the `blender` group; CI has stubs only)

import numpy as np
from mathutils import Matrix  # pyright: ignore[reportMissingModuleSource]  (registered by bpy)
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "assets")
# Local output, not checked in: /build/ is ignored. The renders used to live in docs/kit/.
RENDERS = os.path.join(HERE, "..", "build", "renders")
sys.path.insert(0, HERE)
from kitgen import RX, RY, RZ, T  # noqa: E402  (needs the sys.path line above) Y-up helpers

C = np.array(
    [[1, 0, 0, 0], [0, 0, -1, 0], [0, 1, 0, 0], [0, 0, 0, 1]], dtype=float
)  # Y-up -> Blender Z-up
CI = np.linalg.inv(C)

with open(os.path.join(OUT, "kit.json")) as f:
    KIT = json.load(f)["assets"]
with open(os.path.join(OUT, "chunks.json")) as f:
    CHUNKS = json.load(f)["chunks"]

MESHES = {}


def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    MESHES.clear()
    sc = bpy.context.scene
    sc.render.resolution_x, sc.render.resolution_y = 1280, 720
    sc.render.film_transparent = False
    w = bpy.data.worlds.new("W")
    sc.world = w
    w.use_nodes = True
    return sc


def load_mesh(name):
    """Import the OBJ once, keep the mesh datablock, delete the object."""
    if name in MESHES:
        return MESHES[name]
    before = set(bpy.data.objects)
    bpy.ops.wm.obj_import(
        filepath=os.path.join(OUT, KIT[name]["file"]), forward_axis="NEGATIVE_Z", up_axis="Y"
    )
    ob = next(o for o in bpy.data.objects if o not in before)
    me = ob.data
    assert isinstance(me, bpy.types.Mesh)
    me.name = name
    bpy.data.objects.remove(ob)
    MESHES[name] = me
    return me


def fix_materials():
    for mat in bpy.data.materials:
        if not mat.use_nodes:
            continue
        nt = mat.node_tree
        if nt is None:
            continue
        for n in nt.nodes:
            if isinstance(n, bpy.types.ShaderNodeTexImage):
                n.interpolation = "Closest"
            if isinstance(n, bpy.types.ShaderNodeBsdfPrincipled):
                set_float_input(n, "Roughness", 0.9)
                set_float_input(n, "Specular IOR Level", 0.1)
    for img in bpy.data.images:
        # the stubs only list 'NONE'; real color spaces are defined at runtime by OCIO
        img.colorspace_settings.name = "sRGB"  # pyright: ignore[reportAttributeAccessIssue, reportOptionalMemberAccess]


def set_float_input(node, name, value):
    sock = node.inputs.get(name)
    if isinstance(sock, (bpy.types.NodeSocketFloat, bpy.types.NodeSocketFloatFactor)):
        sock.default_value = value


def place(name, M_yup, coll=None):
    me = load_mesh(name)
    ob = bpy.data.objects.new(name, me)
    (coll or bpy.context.scene.collection).objects.link(ob)
    ob.matrix_world = Matrix(
        (C @ M_yup).tolist()
    )  # mesh data stays Y-up; importer converts via the object matrix
    return ob


def camera(eye, target, fov):
    fov_deg = fov
    """eye/target in Y-up coords."""
    sc = bpy.context.scene
    cam_data = bpy.data.cameras.new("c")
    cam_data.sensor_fit = "HORIZONTAL"
    cam_data.angle = math.radians(fov_deg)
    cam_data.clip_end = 300
    cam = bpy.data.objects.new("cam", cam_data)
    sc.collection.objects.link(cam)
    e = (C @ np.array([*eye, 1.0]))[:3]
    t = (C @ np.array([*target, 1.0]))[:3]
    cam.location = e.tolist()
    tgt = bpy.data.objects.new("tgt", None)
    sc.collection.objects.link(tgt)
    tgt.location = t.tolist()
    con = cam.constraints.new("TRACK_TO")
    assert isinstance(con, bpy.types.TrackToConstraint)
    con.target = tgt
    con.track_axis = "TRACK_NEGATIVE_Z"
    con.up_axis = "UP_Y"
    sc.camera = cam
    return cam


def sun(energy=3.0, rot=(50, 0, 35)):
    sc = bpy.context.scene
    light = bpy.data.lights.new("s", "SUN")
    assert isinstance(light, bpy.types.SunLight)
    light.energy = energy
    light.angle = math.radians(5)
    s = bpy.data.objects.new("sun", light)
    sc.collection.objects.link(s)
    s.rotation_euler = tuple(math.radians(a) for a in rot)
    return s


def workbench(bg=(0.16, 0.17, 0.2), outline=True):
    sc = bpy.context.scene
    sc.render.engine = "BLENDER_WORKBENCH"
    sh = sc.display.shading
    sh.light = "STUDIO"
    sh.color_type = "TEXTURE"
    sh.show_object_outline = outline
    sh.object_outline_color = (0.05, 0.05, 0.06)
    sh.show_cavity = True
    sh.cavity_type = "BOTH"
    sh.curvature_ridge_factor = 0.6
    sh.curvature_valley_factor = 0.8
    sh.show_shadows = True
    sh.shadow_intensity = 0.35
    sh.background_type = "VIEWPORT"
    sh.background_color = bg
    sc.display.render_aa = "8"


def cycles(samples=64, bg=(0.5, 0.6, 0.75), strength=1.0):
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.samples = samples
    sc.cycles.device = "CPU"
    sc.cycles.use_denoising = True
    bgn = sc.world.node_tree.nodes["Background"]
    bgn.inputs[0].default_value = (*bg, 1)
    bgn.inputs[1].default_value = strength


def render(path):
    bpy.context.scene.render.filepath = path
    bpy.ops.render.render(write_still=True)


# ---------------------------------------------------------------- character helpers (same math the game will use)
def player(root_M, stride=35, cat=True):
    # The v3 runner in the game's M4.15a motion: straight limbs, the arms opposite the legs.
    runner(root_M, dict(thigh_l=-stride, thigh_r=stride, arm_l=stride, arm_r=-stride))
    root_M = root_M @ RY(180)  # parts are modelled facing +Z; the runner faces -Z (down the track)
    if cat:
        # The kitten v2 standing beside the runner, as the game places it: 0.65 m to the left
        # and 0.3 m behind, on the floor under the runner's feet (0.8 m below the hips).
        x, y, z = root_M[:3, 3]
        for name, M in cat_on_floor(CAT_POSES["stand"])[0]:
            place(name, T(x - 0.65, y - 0.8, z + 0.3) @ M)


# The runner v3 (M4.15): joint angles in degrees about X (positive swings a hanging limb backward,
# bends a knee, leans the chest or the pelvis forward), plus Y (twist) and Z (spread) where given.
RUNNER_POSES = {
    "rest": dict(arm_z=8, elbow=-12),
    "run": dict(
        root_y=0.86,
        pelvis=8,
        chest=14,
        twist=10,
        head=-12,
        thigh_l=-70,
        knee_l=85,
        foot_l=-10,
        thigh_r=28,
        knee_r=65,
        foot_r=30,
        arm_l=45,
        elbow_l=-60,
        arm_r=-50,
        elbow_r=-85,
        arm_z=10,
    ),
    "passing": dict(
        root_y=0.82,
        pelvis=8,
        chest=12,
        head=-10,
        thigh_l=-15,
        knee_l=30,
        foot_l=0,
        thigh_r=5,
        knee_r=105,
        foot_r=20,
        arm_l=10,
        elbow_l=-80,
        arm_r=-10,
        elbow_r=-80,
        arm_z=10,
    ),
    "jump": dict(
        root_y=1.0,
        pelvis=-5,
        chest=12,
        head=-8,
        thigh_l=-80,
        knee_l=110,
        foot_l=25,
        thigh_r=-55,
        knee_r=120,
        foot_r=30,
        arm_l=-40,
        elbow_l=-70,
        arm_r=-30,
        elbow_r=-70,
        arm_z=35,
    ),
    "slide": dict(
        root_y=0.32,
        pelvis=-50,
        chest=28,
        head=10,
        thigh_l=-40,
        knee_l=8,
        foot_l=-15,
        thigh_r=35,
        knee_r=125,
        foot_r=10,
        arm_l=-30,
        elbow_l=-30,
        arm_r=50,
        elbow_r=-20,
        arm_z=30,
    ),
}


def runner(root_M, pose):
    """Places the fifteen runner v3 parts: the hierarchy of matrices PLAN.md M4.15 asks for."""
    a = lambda key, default=0.0: pose.get(key, default)  # noqa: E731
    at = lambda part, socket: T(*KIT[part]["attach"][socket])  # noqa: E731
    pelvis = root_M @ RY(180) @ RX(a("pelvis"))
    place("runner_pelvis", pelvis)
    chest = pelvis @ at("runner_pelvis", "waist") @ RY(a("twist")) @ RX(a("chest"))
    place("runner_chest", chest)
    place("runner_head", chest @ at("runner_chest", "neck") @ RX(a("head")))
    for side, sgn in (("l", -1), ("r", 1)):
        upper = (
            chest
            @ at("runner_chest", "shoulder_" + side)
            @ RZ(sgn * a("arm_z"))
            @ RX(a("arm_" + side))
        )
        place("runner_upper_arm", upper)
        fore = upper @ at("runner_upper_arm", "elbow") @ RX(a("elbow_" + side, a("elbow")))
        place("runner_forearm", fore)
        place("runner_hand", fore @ at("runner_forearm", "wrist"))
        thigh = pelvis @ at("runner_pelvis", "hip_" + side) @ RX(a("thigh_" + side))
        place("runner_thigh", thigh)
        shin = thigh @ at("runner_thigh", "knee") @ RX(a("knee_" + side))
        place("runner_shin", shin)
        place("runner_foot", shin @ at("runner_shin", "ankle") @ RX(a("foot_" + side)))


# The kitten v2 (M4.16): joint angles in degrees about X, signs as the runner's (positive swings a
# hanging leg backward, bends the hind knee, pitches the hips or the chest nose-down, tips the
# tail forward over the back); `tail_z` sweeps the tail sideways. `_l`/`_r` override a pair.
CAT_POSES = {
    "stand": dict(
        thigh=-20,
        shank=42,
        hind_paw=-22,
        arm=16,
        forearm=-16,
        head=-6,
        tail_base=-30,
        tail_mid=40,
        tail_tip=55,
        tail_z=8,
    ),
    "sit": dict(
        hips=-45,
        chest=-2,
        head=42,
        thigh=-40,
        shank=150,
        hind_paw=-65,
        arm=45,
        forearm=0,
        front_paw=2,
        tail_base=-42,
        tail_mid=-5,
        tail_tip=25,
    ),
    "reach": dict(  # flight, stretched: front legs reaching, hind legs trailing
        hips=-6,
        chest=-6,
        head=10,
        arm_l=-62,
        arm_r=-48,
        forearm=-8,
        front_paw=-10,
        thigh_l=55,
        thigh_r=45,
        shank=15,
        hind_paw=25,
        tail_base=-70,
        tail_mid=10,
        tail_tip=15,
    ),
    "strike": dict(  # the lead front paw lands, the hind legs swing forward
        hips=6,
        chest=4,
        head=-4,
        arm_l=-12,
        arm_r=20,
        forearm_l=-4,
        forearm_r=-60,
        front_paw_l=0,
        front_paw_r=55,
        thigh_l=-10,
        thigh_r=5,
        shank_l=60,
        shank_r=50,
        hind_paw_l=10,
        hind_paw_r=15,
        tail_base=-60,
        tail_mid=20,
        tail_tip=20,
    ),
    "gather": dict(  # flight, crouched: back arched, all four paws under the belly
        hips=12,
        chest=22,
        head=-20,
        arm_l=45,
        arm_r=35,
        forearm=-30,
        front_paw=70,
        thigh_l=-62,
        thigh_r=-50,
        shank=75,
        hind_paw=-10,
        tail_base=-45,
        tail_mid=25,
        tail_tip=25,
    ),
    "push": dict(  # the hind legs drive off, the front legs reach for the next stride
        hips=-10,
        chest=-8,
        head=12,
        arm_l=-40,
        arm_r=-25,
        forearm=-20,
        front_paw=-5,
        thigh_l=28,
        thigh_r=18,
        shank_l=30,
        shank_r=40,
        hind_paw_l=10,
        hind_paw_r=0,
        tail_base=-65,
        tail_mid=15,
        tail_tip=15,
    ),
}


def cat_parts(root_M, pose):
    """The eighteen kitten v2 parts as (mesh, model matrix): the hierarchy PLAN.md M4.16 asks for.
    The kitten faces -Z, as the runner does."""

    def a(key, side=""):
        return pose.get(key + side, pose.get(key, 0.0))

    def at(part, socket):
        return T(*KIT[part]["attach"][socket])

    out = []
    hips = root_M @ RY(180) @ RX(a("hips"))
    out.append(("kitten_hips", hips))
    chest = hips @ at("kitten_hips", "waist") @ RX(a("chest"))
    out.append(("kitten_chest", chest))
    out.append(
        ("kitten_head", chest @ at("kitten_chest", "neck") @ RY(a("head_y")) @ RX(a("head")))
    )
    for side in ("_l", "_r"):
        upper = chest @ at("kitten_chest", "shoulder" + side) @ RX(a("arm", side))
        out.append(("kitten_upper_arm", upper))
        fore = upper @ at("kitten_upper_arm", "elbow") @ RX(a("forearm", side))
        out.append(("kitten_forearm", fore))
        out.append(
            ("kitten_front_paw", fore @ at("kitten_forearm", "wrist") @ RX(a("front_paw", side)))
        )
        thigh = hips @ at("kitten_hips", "hip" + side) @ RX(a("thigh", side))
        out.append(("kitten_thigh", thigh))
        shank = thigh @ at("kitten_thigh", "knee") @ RX(a("shank", side))
        out.append(("kitten_shank", shank))
        out.append(
            ("kitten_hind_paw", shank @ at("kitten_shank", "hock") @ RX(a("hind_paw", side)))
        )
    base = hips @ at("kitten_hips", "tail") @ RZ(a("tail_z")) @ RX(a("tail_base"))
    out.append(("kitten_tail_base", base))
    mid = base @ at("kitten_tail_base", "mid") @ RX(a("tail_mid"))
    out.append(("kitten_tail_mid", mid))
    out.append(("kitten_tail_tip", mid @ at("kitten_tail_mid", "tip") @ RX(a("tail_tip"))))
    return out


def obj_vertices(name):
    with open(os.path.join(OUT, KIT[name]["file"])) as f:
        return np.array([[float(v) for v in ln.split()[1:4]] for ln in f if ln.startswith("v ")])


def cat_on_floor(pose):
    """The parts with the root raised so the lowest vertex touches y = 0, and that root height."""
    parts = cat_parts(T(0, 0, 0), pose)
    low = min(
        float((np.c_[obj_vertices(n), np.ones(len(obj_vertices(n)))] @ M.T)[:, 1].min())
        for n, M in parts
    )
    return cat_parts(T(0, -low, 0), pose), -low


CAT_VIEWS = {
    "side": ((1.6, 0.35, -0.15), (0, 0.24, -0.15)),
    "front": ((0.7, 0.45, -1.3), (0, 0.24, -0.1)),
    "back": ((-0.55, 0.85, 1.0), (0, 0.24, -0.1)),  # behind and above, like the gameplay camera
}


def cat_sheet(poses=tuple(CAT_POSES), views=("side", "front", "back")):
    """One Workbench tile per pose and view, joined into blender_cat_sheet.png."""
    tmp = os.path.join(RENDERS, "_tmp_cat")
    os.makedirs(tmp, exist_ok=True)
    tw, th = 400, 340
    sheet_img = Image.new("RGB", (len(poses) * tw, len(views) * th + 30), (40, 42, 48))
    dr = ImageDraw.Draw(sheet_img)
    for i, pose in enumerate(poses):
        parts, root_y = cat_on_floor(CAT_POSES[pose])
        dr.text((i * tw + 10, 8), f"{pose}  (hips {root_y:.3f} m)", fill=(230, 228, 220))
        for j, view in enumerate(views):
            sc = reset_scene()
            sc.render.resolution_x, sc.render.resolution_y = tw, th
            for name, M in parts:
                place(name, M)
            place("floor_tile_a", T(0, 0, 0))
            fix_materials()
            eye, target = CAT_VIEWS[view]
            camera(eye, target, 30)
            workbench(bg=(0.62, 0.64, 0.68))
            path = os.path.join(tmp, f"{pose}_{view}.png")
            render(path)
            sheet_img.paste(Image.open(path).convert("RGB"), (i * tw, 30 + j * th))
    sheet_img.save(os.path.join(RENDERS, "blender_cat_sheet.png"))
    reset_scene()  # the stand pose as a .blend, to open or append in Blender
    for name, M in cat_on_floor(CAT_POSES["stand"])[0]:
        place(name, M)
    fix_materials()
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(RENDERS, "kitten_v2_stand.blend"))
    print("wrote blender_cat_sheet.png")


def build_chunk(name, repeat=2, with_player=True):
    c = CHUNKS[name]
    for r in range(repeat):
        for p in c["placements"]:
            x, y, z = p["pos"]
            place(
                p["asset"], T(x, y, z - 12 * r) @ RY(p["rot_y"]) @ np.diag([p["scale"]] * 3 + [1.0])
            )
    if with_player:
        player(T(0, 0.8, -1.2))


# ---------------------------------------------------------------- outputs
def sheet():
    names = list(KIT.keys())
    tiles = []
    tmp = os.path.join(RENDERS, "_tmp_sheet")
    os.makedirs(tmp, exist_ok=True)
    for name in names:
        sc = reset_scene()
        sc.render.resolution_x = sc.render.resolution_y = 360
        lo, hi = np.array(KIT[name]["bounds_min"]), np.array(KIT[name]["bounds_max"])
        ctr = (lo + hi) / 2
        r = max(np.linalg.norm(hi - lo) / 2, 0.3)
        place(name, np.eye(4))
        fix_materials()
        d = np.array([1.3, 0.9, 1.7])
        d /= np.linalg.norm(d)
        camera(ctr + d * r * 2.9, ctr, 36)
        workbench(bg=(0.2, 0.21, 0.24))
        path = os.path.join(tmp, name + ".png")
        render(path)
        tiles.append((name, path))
    cols = 7
    rows = math.ceil(len(tiles) / cols)
    tw = 360
    sheet = Image.new("RGB", (cols * tw, rows * (tw + 34)), (40, 42, 48))
    dr = ImageDraw.Draw(sheet)
    for i, (name, path) in enumerate(tiles):
        x, y = (i % cols) * tw, (i // cols) * (tw + 34)
        sheet.paste(Image.open(path).convert("RGB"), (x, y + 34))
        a = KIT[name]
        dr.text(
            (x + 8, y + 6),
            f"{name}  {a['tris']} tris  {a['size'][0]}x{a['size'][1]}x{a['size'][2]} m",
            fill=(230, 228, 220),
        )
    sheet.save(os.path.join(RENDERS, "blender_kit_sheet.png"))
    print("wrote blender_kit_sheet.png")


CAM = dict(eye=(0, 2.5, 3.0), target=(0, 1.1, -8), fov=62)


def chunks(only=None):
    for name in only or CHUNKS:
        reset_scene()
        build_chunk(name)
        fix_materials()
        outdoor = CHUNKS[name]["ceiling_y"] is None
        camera(**CAM)
        workbench(bg=(0.59, 0.78, 0.93) if outdoor else (0.16, 0.17, 0.2))
        render(os.path.join(RENDERS, f"blender_chunk_{name}.png"))
        print("wrote", f"blender_chunk_{name}.png")


def beauty(only=("desk_area", "thai_area", "entrance")):
    for name in only:
        sc = reset_scene()
        build_chunk(name)
        fix_materials()
        outdoor = CHUNKS[name]["ceiling_y"] is None
        camera(**CAM)
        sun(4.0 if outdoor else 1.5)
        cycles(
            samples=48,
            bg=(0.55, 0.72, 0.95) if outdoor else (0.35, 0.37, 0.42),
            strength=1.0 if outdoor else 0.9,
        )
        if not outdoor:  # interior: light from the ceiling strips
            for z in (-3, -7, -11, -15, -19):
                for x in (-3, 0, 3):
                    area = bpy.data.lights.new("l", "AREA")
                    assert isinstance(area, bpy.types.AreaLight)
                    area.energy = 120
                    area.size = 1.2
                    area.size_y = 0.3
                    area.shape = "RECTANGLE"
                    l = bpy.data.objects.new("l", area)
                    sc.collection.objects.link(l)
                    l.location = (C @ np.array([x, 2.85, z, 1.0]))[:3].tolist()
        render(os.path.join(RENDERS, f"blender_beauty_{name}.png"))
        print("wrote", f"blender_beauty_{name}.png")


RUNNER_VIEWS = {
    "front": ((1.4, 1.5, -2.6), 0.85),
    "side": ((2.9, 1.2, 0.0), 0.85),
    "back": ((-0.9, 2.0, 2.8), 0.85),  # roughly the gameplay camera: behind and above
}


def runner_sheet(
    poses=("rest", "run", "passing", "jump", "slide"), views=("front", "side", "back")
):
    """One Workbench tile per pose and view, joined into blender_runner_sheet.png."""
    tmp = os.path.join(RENDERS, "_tmp_runner")
    os.makedirs(tmp, exist_ok=True)
    tw, th = 420, 560
    sheet_img = Image.new("RGB", (len(poses) * tw, len(views) * th + 30), (40, 42, 48))
    dr = ImageDraw.Draw(sheet_img)
    for i, pose in enumerate(poses):
        dr.text((i * tw + 10, 8), pose, fill=(230, 228, 220))
        for j, view in enumerate(views):
            sc = reset_scene()
            sc.render.resolution_x, sc.render.resolution_y = tw, th
            p = RUNNER_POSES[pose]
            runner(T(0, p.get("root_y", 0.80), 0), p)
            place("floor_tile_a", T(0, 0, 0))
            fix_materials()
            eye, ty = RUNNER_VIEWS[view]
            camera(eye, (0, ty if pose != "slide" else 0.45, 0), 38)
            workbench(bg=(0.2, 0.21, 0.24))
            path = os.path.join(tmp, f"{pose}_{view}.png")
            render(path)
            sheet_img.paste(Image.open(path).convert("RGB"), (i * tw, 30 + j * th))
    sheet_img.save(os.path.join(RENDERS, "blender_runner_sheet.png"))
    reset_scene()  # the run pose as a .blend, to open or append in Blender
    runner(T(0, RUNNER_POSES["run"]["root_y"], 0), RUNNER_POSES["run"])
    fix_materials()
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(RENDERS, "runner_v3_run.blend"))
    print("wrote blender_runner_sheet.png")


if __name__ == "__main__":
    os.makedirs(RENDERS, exist_ok=True)
    what = sys.argv[1] if len(sys.argv) > 1 else "all"
    if what in ("sheet", "all"):
        sheet()
    if what in ("chunks", "all"):
        chunks()
    if what in ("beauty", "all"):
        beauty()
    if what == "runner":
        runner_sheet()
    if what == "cat":
        cat_sheet()
    if what.startswith("chunk:"):
        chunks([what.split(":")[1]])
