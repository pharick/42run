#!/usr/bin/env python3
"""Tiny software renderer: loads the exported OBJs (independently of kitgen) and
draws flat-shaded previews with matplotlib.  Also doubles as a loader sanity check."""

import json
import math
import os

import matplotlib
import numpy as np

matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.collections import PolyCollection
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "assets")
# Local output, not checked in: /build/ is ignored. The renders used to live in docs/kit/.
RENDERS = os.path.join(HERE, "..", "build", "renders")


# ---------------------------------------------------------------- OBJ loading
def load_obj(path):
    v, vt, vn, faces = [], [], [], []
    with open(path) as f:
        for line in f:
            p = line.split()
            if not p:
                continue
            if p[0] == "v":
                v.append([float(x) for x in p[1:4]])
            elif p[0] == "vt":
                vt.append([float(x) for x in p[1:3]])
            elif p[0] == "vn":
                vn.append([float(x) for x in p[1:4]])
            elif p[0] == "f":
                tri = []
                for tok in p[1:]:
                    a, b, c = tok.split("/")
                    tri.append((int(a) - 1, int(b) - 1, int(c) - 1))
                assert len(tri) == 3, "non-triangle face"
                faces.append(tri)
    return np.array(v), np.array(vt), np.array(vn), faces


palette_img = Image.open(os.path.join(OUT, "palette.png")).convert("RGB")
PW, PH = palette_img.size


def sample(uv):
    x = min(PW - 1, int(uv[0] * PW))
    y = min(PH - 1, int((1 - uv[1]) * PH))
    return np.array(palette_img.getpixel((x, y))) / 255.0


# ---------------------------------------------------------------- camera / shading
LIGHT = np.array([0.4, 1.0, 0.6])
LIGHT /= np.linalg.norm(LIGHT)


def look_at(eye, target, up=(0, 1, 0)):
    eye, target, up = (np.array(x, dtype=float) for x in (eye, target, up))
    f = target - eye
    f /= np.linalg.norm(f)
    s = np.cross(f, up)
    s /= np.linalg.norm(s)
    u = np.cross(s, f)
    m = np.eye(4)
    m[0, :3] = s
    m[1, :3] = u
    m[2, :3] = -f
    m[:3, 3] = -m[:3, :3] @ eye
    return m


def shade(base, n, toon=True):
    d = max(0.0, float(n @ LIGHT))
    if toon:
        d = 0.35 if d < 0.25 else (0.7 if d < 0.65 else 1.0)
    k = 0.38 + 0.62 * d
    return np.clip(base * k, 0, 1)


def render(ax, instances, eye, target, fov=35, fog=None, toon=True):
    """instances: list of (verts, vts, vns, faces, model_matrix)"""
    view = look_at(eye, target)
    polys, depths, cols = [], [], []
    for v, vt, vn, faces, M in instances:
        vw = (np.c_[v, np.ones(len(v))] @ M.T)[:, :3]
        R = M[:3, :3]
        vcam = (np.c_[vw, np.ones(len(vw))] @ view.T)[:, :3]
        f = 1 / math.tan(math.radians(fov) / 2)
        for tri in faces:
            idx = [t[0] for t in tri]
            pc = vcam[idx]
            if np.any(pc[:, 2] > -0.05):
                continue
            n = R @ vn[tri[0][2]]
            n /= np.linalg.norm(n)
            # backface cull in world space: view vector to the face
            if (n @ (vw[idx].mean(0) - np.array(eye))) > 0:
                continue
            proj = np.c_[pc[:, 0] * f / -pc[:, 2], pc[:, 1] * f / -pc[:, 2]]
            col = shade(sample(vt[tri[0][1]]), n, toon)
            z = -pc[:, 2].mean()
            if fog:
                t = np.clip((z - fog[0]) / (fog[1] - fog[0]), 0, 1)
                col = col * (1 - t) + np.array(fog[2]) * t
            polys.append(proj)
            depths.append(z)
            cols.append(col)
    order = np.argsort(depths)[::-1]
    pc = PolyCollection(
        [polys[i] for i in order],
        facecolors=[cols[i] for i in order],
        edgecolors=[cols[i] for i in order],
        linewidths=0.4,
    )
    ax.add_collection(pc)
    ax.set_aspect("equal")
    ax.axis("off")


# ---------------------------------------------------------------- contact sheet
def contact_sheet(kit):
    names = list(kit["assets"].keys())
    cols = 5
    rows = math.ceil(len(names) / cols)
    fig, axes = plt.subplots(rows, cols, figsize=(cols * 3.0, rows * 3.0), facecolor="#2a2d33")
    for ax in axes.flat:
        ax.axis("off")
    for ax, name in zip(axes.flat, names, strict=False):  # grid has spare cells
        a = kit["assets"][name]
        mesh = load_obj(os.path.join(OUT, a["file"]))
        lo, hi = np.array(a["bounds_min"]), np.array(a["bounds_max"])
        c = (lo + hi) / 2
        r = np.linalg.norm(hi - lo) / 2
        eye = c + np.array([1.4, 1.1, 1.8]) / np.linalg.norm([1.4, 1.1, 1.8]) * r * 3.2
        render(ax, [(*mesh, np.eye(4))], eye, c, fov=32)
        ax.set_xlim(-1.25, 1.25)
        ax.set_ylim(-1.25, 1.25)
        ax.set_title(
            f"{name}\n{a['tris']} tris  {a['size'][0]}×{a['size'][1]}×{a['size'][2]} m",
            color="#e8e6df",
            fontsize=9,
            pad=4,
        )
    fig.suptitle(
        "42run kit – vertical slice (flat/toon preview, palette.png)", color="#e8e6df", fontsize=13
    )
    fig.tight_layout()
    fig.savefig(os.path.join(RENDERS, "preview_kit.png"), dpi=110, facecolor=fig.get_facecolor())


# ---------------------------------------------------------------- composed chunk
def T(x: float = 0, y: float = 0, z: float = 0):
    m = np.eye(4)
    m[:3, 3] = (x, y, z)
    return m


def RY(deg):
    a = math.radians(deg)
    c, s = math.cos(a), math.sin(a)
    return np.array([[c, 0, s, 0], [0, 1, 0, 0], [-s, 0, c, 0], [0, 0, 0, 1.0]])


def RX(deg):
    a = math.radians(deg)
    c, s = math.cos(a), math.sin(a)
    return np.array([[1, 0, 0, 0], [0, c, -s, 0], [0, s, c, 0], [0, 0, 0, 1.0]])


def chunk_scene(kit):
    cache = {}

    def M(name):
        if name not in cache:
            cache[name] = load_obj(os.path.join(OUT, kit["assets"][name]["file"]))
        return cache[name]

    inst = []
    names = []

    def put(name, xf):
        inst.append((*M(name), xf))
        names.append(name)

    L = 24  # two chunks
    for zi in range(L // 2):
        for xi in range(-3, 3):
            z = -zi * 2 - 1
            x = xi * 2 + 1
            put("floor_tile_a" if (xi + zi) % 2 == 0 else "floor_tile_b", T(x, 0, z))
    for zi in range(L // 2):
        for xi in range(-3, 3):
            put("ceiling_tile", T(xi * 2 + 1, 3.0, -zi * 2 - 1))
        if zi % 2 == 0:
            for x in (-3, 0, 3):
                put("ceiling_light", T(x, 3.0, -zi * 2 - 1))
    for zi in range(L // 2):  # side walls, facing in
        z = -zi * 2 - 1
        left = "wall_window" if zi % 3 == 1 else ("door" if zi == 4 else "wall")
        put(left, T(-6, 0, z) @ RY(-90))
        put("wall_window" if zi % 3 == 2 else "wall", T(6, 0, z) @ RY(90))
    put("thai_gable", T(-6, 3.0, -9) @ RY(-90))
    for z in (-2, -8, -14, -20):  # pillars + beams
        put("pillar", T(-5.6, 0, z))
        put("pillar", T(5.6, 0, z))
        for xi in range(-3, 3):
            put("ceiling_beam", T(xi * 2 + 1, 2.8, z))
    for z in (-3, -5, -7, -13, -15, -17, -19):  # computer-lab rows outside the lanes
        for side in (-1, 1):
            put("desk", T(side * 4.3, 0, z) @ RY(-90 * side))
            put("imac", T(side * 4.3, 0.75, z) @ RY(-90 * side))
            put("chair", T(side * 3.5, 0, z) @ RY(-90 * side))
    put("locker", T(-5.7, 0, -11))
    put("locker", T(-5.7, 0, -11.5))
    put("locker", T(-5.7, 0, -12))
    put("plant", T(5.3, 0, -10.5))
    put("plant", T(-5.3, 0, -0.6))
    put("sign", T(5.2, 0, -5.8) @ RY(-30))
    put("spirit_house", T(5.3, 0, -22) @ RY(-20))
    # obstacles across the lanes
    put("barrier", T(2, 0, -6))
    put("crate", T(-2, 0, -9))
    put("chair_stack", T(0, 0, -12))
    put("low_bar", T(-1, 0, -16))
    put("crate", T(2, 0, -19))
    put("barrier", T(-2, 0, -21))
    for i, z in enumerate((-13, -14, -15)):  # coins
        put("coin", T(-2, 1.0, z) @ RY(i * 30))
    for i, z in enumerate((-18, -19, -20)):
        put("coin", T(0, 1.0, z) @ RY(i * 30))
    # character, mid-stride, lane 0: the v3 runner's hierarchy (assets/README.md), straight limbs
    assets = kit["assets"]

    def at(part, socket):
        return T(*assets[part]["attach"][socket])

    sw = 35
    pelvis = T(0, 0.80, -2) @ RY(180)  # modelled facing +Z; the runner faces down the track
    chest = pelvis @ at("runner_pelvis", "waist")
    put("runner_pelvis", pelvis)
    put("runner_chest", chest)
    put("runner_head", chest @ at("runner_chest", "neck"))
    for side, sign in (("l", 1), ("r", -1)):
        upper = chest @ at("runner_chest", "shoulder_" + side) @ RX(sign * sw)
        fore = upper @ at("runner_upper_arm", "elbow")
        put("runner_upper_arm", upper)
        put("runner_forearm", fore)
        put("runner_hand", fore @ at("runner_forearm", "wrist"))
        thigh = pelvis @ at("runner_pelvis", "hip_" + side) @ RX(-sign * sw)
        shin = thigh @ at("runner_thigh", "knee")
        put("runner_thigh", thigh)
        put("runner_shin", shin)
        put("runner_foot", shin @ at("runner_shin", "ankle"))

    fog = (6, 30, (0.16, 0.17, 0.2))
    # gameplay camera (behind + above the runner)
    fig, ax = plt.subplots(figsize=(12, 7), facecolor=fog[2])
    render(ax, inst, eye=(0, 2.5, 3.2), target=(0, 1.1, -8), fov=62, fog=fog)
    ax.set_xlim(-0.95, 0.95)
    ax.set_ylim(-0.55, 0.55)
    ax.set_title(
        "42run – computer-lab chunk, gameplay camera (fog + toon shading simulated)",
        color="#e8e6df",
        fontsize=11,
    )
    fig.tight_layout()
    fig.savefig(
        os.path.join(RENDERS, "preview_chunk_gameplay.png"), dpi=120, facecolor=fig.get_facecolor()
    )
    # overview camera
    fig, ax = plt.subplots(figsize=(12, 7), facecolor=fog[2])
    no_ceiling = [i for i, n in zip(inst, names, strict=True) if not n.startswith("ceiling")]
    render(ax, no_ceiling, eye=(12, 9, 6), target=(0, 1, -10), fov=45, fog=(10, 45, fog[2]))
    ax.set_xlim(-0.75, 0.75)
    ax.set_ylim(-0.5, 0.45)
    ax.set_title(
        "42run – same chunk, overview (two 12 m chunks, lanes at x = -2, 0, +2)",
        color="#e8e6df",
        fontsize=11,
    )
    fig.tight_layout()
    fig.savefig(
        os.path.join(RENDERS, "preview_chunk_overview.png"), dpi=120, facecolor=fig.get_facecolor()
    )
    return len(inst), sum(len(i[3]) for i in inst)


if __name__ == "__main__":
    os.makedirs(RENDERS, exist_ok=True)
    with open(os.path.join(OUT, "kit.json")) as f:
        kit = json.load(f)
    contact_sheet(kit)
    n, tris = chunk_scene(kit)
    print(f"scene: {n} instances, {tris} triangles")
