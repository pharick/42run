#!/usr/bin/env python3
"""
42run modular asset kit generator.

Produces grid-snapped, low-poly OBJ meshes whose UVs point at swatches of a
single palette PNG (palette.png).  Edit the numbers, re-run, re-export.

Conventions (match them in your engine):
  * 1 unit = 1 metre, Y up, right-handed, OpenGL front face = CCW.
  * Track runs along -Z (player runs toward -Z).  X is lateral: lanes at -2, 0, +2.
  * Pivot = (0, 0, 0) at the bottom-centre of every prop, except character limbs
    whose pivot sits at the joint so you can rotate them in code.
  * Triangulated faces, flat normals, "v/vt/vn" indices, one object per file.

Run:  uv run tools/kitgen.py       -> writes assets/models/*.obj (+ palette.mtl), assets/palette.png,
                                      assets/emissive_light_mask.png, assets/kit.json

kit.json is generated, never edited by hand: an asset's spawn data (`context`, M3.6)
and its point light (`light`, M3.7c) live on its register(...) call. tools/json2kit.py turns kit.json into the kit.txt the game reads.
"""

import json
import math
import os
import re
from typing import Any

import numpy as np
from PIL import Image

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "assets")

# --------------------------------------------------------------------------- palette
# 8 columns x 6 rows of swatches.  UV of a swatch = its centre.
# Rows 0-3 follow the concept board's palette (black / gray / off-white / teal / blue / orange / tan / light gray / olive / slate).
PALETTE_COLS, PALETTE_ROWS = 8, 6
PALETTE = {
    # row 0 - architecture
    "cream": (0, 0, (240, 240, 238)),  # off-white walls
    "warm_gray": (1, 0, (208, 208, 206)),  # light gray trims
    "charcoal": (2, 0, (31, 31, 33)),  # black
    "tile_light": (3, 0, (218, 216, 210)),
    "tile_dark": (4, 0, (190, 188, 182)),
    "concrete": (5, 0, (140, 140, 140)),  # gray
    "wood": (6, 0, (201, 173, 123)),  # tan
    "wood_dark": (7, 0, (122, 96, 62)),
    # row 1 - lab props
    "black": (0, 1, (24, 24, 26)),
    "screen_glow": (1, 1, (120, 214, 222)),
    "screen_dark": (2, 1, (26, 40, 56)),
    "silver": (3, 1, (214, 216, 218)),
    "chair_blue": (4, 1, (45, 79, 180)),  # blue
    "chair_black": (5, 1, (44, 46, 50)),
    "leaf": (6, 1, (119, 138, 108)),  # olive
    "leaf_dark": (7, 1, (78, 98, 70)),
    # row 2 - Thai accents
    "gold": (0, 2, (228, 178, 54)),
    "thai_red": (1, 2, (176, 44, 48)),
    "jade": (2, 2, (52, 140, 120)),
    "saffron": (3, 2, (242, 140, 59)),  # orange
    "white": (4, 2, (248, 248, 246)),
    "terracotta": (5, 2, (178, 96, 66)),
    "navy": (6, 2, (34, 46, 84)),
    "sign_white": (7, 2, (236, 238, 240)),
    # row 3 - character / hazards
    "skin": (0, 3, (232, 196, 164)),
    "hair": (1, 3, (58, 42, 34)),
    "shirt": (2, 3, (34, 34, 38)),  # hoodie black
    "pants": (3, 3, (52, 54, 60)),  # cargo pants
    "shoes": (4, 3, (244, 244, 244)),
    "hazard_yel": (5, 3, (240, 196, 36)),
    "hazard_blk": (6, 3, (34, 34, 36)),
    "coin": (7, 3, (250, 206, 70)),
    # row 4 - new environment
    "cardboard": (0, 4, (205, 164, 108)),
    "cardboard_dk": (1, 4, (160, 120, 72)),
    "glass": (2, 4, (166, 214, 226)),  # tinted glass
    "slate": (3, 4, (111, 122, 123)),  # mullions / metal
    "teal": (4, 4, (26, 160, 164)),  # 42 teal accent
    "sky": (5, 4, (150, 200, 238)),
    "trunk": (6, 4, (107, 75, 46)),
    "bark_dark": (7, 4, (70, 48, 30)),
    # row 5 - cat + collectibles
    "cat": (0, 5, (22, 22, 26)),
    "cat_eye": (1, 5, (222, 228, 80)),
    "tea": (2, 5, (232, 137, 58)),
    "tea_cream": (3, 5, (245, 230, 200)),
    "flower": (4, 5, (244, 208, 63)),
    "flower_core": (5, 5, (224, 123, 32)),
    "lantern": (6, 5, (216, 48, 58)),
    "knee_gray": (7, 5, (140, 140, 140)),
}


# Swatches the shader draws unlit (M3.7): monitors and light fixtures. Written to
# emissive_light_mask.png in the palette's layout, red 1 where the swatch is emissive.
EMISSIVE = frozenset({"white", "screen_glow"})
assert PALETTE.keys() >= EMISSIVE

# Swatches the shader blends over what is behind them (M4.12), with their opacity; every other
# swatch is opaque. The same mask carries it in green: 1 opaque, less for these. Their faces
# go last in each OBJ, after a `usemtl BLENDED_MATERIAL` line, so a mesh is two index ranges.
OPACITY = {"glass": 0.3}
BLENDED_MATERIAL = "glass"
assert PALETTE.keys() >= OPACITY.keys()
assert all(0.0 < a < 1.0 for a in OPACITY.values())


def swatch_uv(name):
    c, r, _ = PALETTE[name]
    return ((c + 0.5) / PALETTE_COLS, 1.0 - (r + 0.5) / PALETTE_ROWS)


def write_swatch_grid(path, color_of, background, scale=16):
    """One pixel per swatch, scaled up with nearest sampling; unused cells get `background`."""
    img = Image.new("RGB", (PALETTE_COLS, PALETTE_ROWS), background)
    for name, (c, r, _) in PALETTE.items():
        img.putpixel((c, r), color_of(name))
    img = img.resize((PALETTE_COLS * scale, PALETTE_ROWS * scale), Image.Resampling.NEAREST)
    img.save(path)


def write_palette(path, scale=16):
    write_swatch_grid(path, lambda name: PALETTE[name][2], (255, 0, 255), scale)


def mask_pixel(name):
    """Red 255 where the swatch is emissive; green its opacity, 255 opaque; blue unused."""
    return (255 if name in EMISSIVE else 0, round(255 * OPACITY.get(name, 1.0)), 0)


def write_emissive_light_mask(path, scale=16):
    write_swatch_grid(path, mask_pixel, (0, 255, 0), scale)


# --------------------------------------------------------------------------- mesh
def T(x: float = 0, y: float = 0, z: float = 0):
    m = np.eye(4)
    m[:3, 3] = (x, y, z)
    return m


def S(x: float = 1, y: float = 1, z: float = 1):
    return np.diag([x, y, z, 1.0])


def RY(deg):
    a = math.radians(deg)
    c, s = math.cos(a), math.sin(a)
    return np.array([[c, 0, s, 0], [0, 1, 0, 0], [-s, 0, c, 0], [0, 0, 0, 1.0]])


def RX(deg):
    a = math.radians(deg)
    c, s = math.cos(a), math.sin(a)
    return np.array([[1, 0, 0, 0], [0, c, -s, 0], [0, s, c, 0], [0, 0, 0, 1.0]])


def RZ(deg):
    a = math.radians(deg)
    c, s = math.cos(a), math.sin(a)
    return np.array([[c, -s, 0, 0], [s, c, 0, 0], [0, 0, 1, 0], [0, 0, 0, 1.0]])


class Mesh:
    """List of planar polygons (CCW from outside) each tagged with a swatch name."""

    def __init__(self):
        self.polys = []  # (np.array Nx3, color)

    def poly(self, pts, color):
        self.polys.append((np.array(pts, dtype=float), color))
        return self

    def add(self, other, xf=None):
        for pts, col in other.polys:
            if xf is not None:
                h = np.c_[pts, np.ones(len(pts))] @ xf.T
                pts = h[:, :3]
            self.polys.append((pts.copy(), col))
        return self

    def transformed(self, xf):
        return Mesh().add(self, xf)

    def bounds(self):
        allp = np.vstack([p for p, _ in self.polys])
        return allp.min(0), allp.max(0)

    def tri_count(self):
        return sum(len(p) - 2 for p, _ in self.polys)

    def write_obj(self, path, name):
        verts, uvs, norms = [], [], []
        uv_index, n_index, v_index = {}, {}, {}
        lines = [f"# 42run kit - {name}", "mtllib palette.mtl", f"o {name}", "usemtl palette"]
        faces = []
        # Opaque polygons first, blended ones last; the sort is stable, so each keeps its order.
        polys = sorted(self.polys, key=lambda poly: poly[1] in OPACITY)
        opaque_faces = None  # faces before the first blended polygon; None: no blended ones
        for pts, col in polys:
            if col in OPACITY and opaque_faces is None:
                opaque_faces = len(faces)
            n = np.cross(pts[1] - pts[0], pts[2] - pts[0])
            ln = np.linalg.norm(n)
            if ln < 1e-9:
                continue
            n = n / ln
            nk = tuple(np.round(n, 4))
            if nk not in n_index:
                n_index[nk] = len(norms) + 1
                norms.append(nk)
            uv = swatch_uv(col)
            if uv not in uv_index:
                uv_index[uv] = len(uvs) + 1
                uvs.append(uv)
            idx = []
            for p in pts:
                pk = tuple(np.round(p, 5))
                if pk not in v_index:
                    v_index[pk] = len(verts) + 1
                    verts.append(pk)
                idx.append(v_index[pk])
            # fan triangulation (all polys are convex)
            for i in range(1, len(idx) - 1):
                faces.append((idx[0], idx[i], idx[i + 1], uv_index[uv], n_index[nk]))
        for v in verts:
            lines.append(f"v {v[0]:.5f} {v[1]:.5f} {v[2]:.5f}")
        for u in uvs:
            lines.append(f"vt {u[0]:.5f} {u[1]:.5f}")
        for n in norms:
            # + 0.0 turns a negative zero into 0.0000, so the files do not depend on numpy's sign
            lines.append(f"vn {n[0] + 0.0:.4f} {n[1] + 0.0:.4f} {n[2] + 0.0:.4f}")
        for i, (a, b, c, t, n) in enumerate(faces):
            if i == opaque_faces:
                lines.append(f"usemtl {BLENDED_MATERIAL}")
            lines.append(f"f {a}/{t}/{n} {b}/{t}/{n} {c}/{t}/{n}")
        with open(path, "w") as f:
            f.write("\n".join(lines) + "\n")
        return len(verts), len(faces)


# --------------------------------------------------------------------------- primitives
def box(x0, y0, z0, x1, y1, z1, color, top=None, bottom=None, sides=None):
    """Axis-aligned box.  `color` is the default; override top/bottom/sides."""
    m = Mesh()
    top = top or color
    bottom = bottom or color
    sides = sides or color
    m.poly([(x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0)], top)  # +Y
    m.poly([(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)], bottom)  # -Y
    m.poly([(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], sides)  # +Z
    m.poly([(x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0)], sides)  # -Z
    m.poly([(x1, y0, z1), (x1, y0, z0), (x1, y1, z0), (x1, y1, z1)], sides)  # +X
    m.poly([(x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)], sides)  # -X
    return m


def cbox(cx, cy, cz, w, h, d, color, **kw):
    """Box by centre-bottom (cx, cy, cz) and size."""
    return box(cx - w / 2, cy, cz - d / 2, cx + w / 2, cy + h, cz + d / 2, color, **kw)


def prism(
    n,
    radius,
    height,
    color,
    top=None,
    cx: float = 0,
    cy: float = 0,
    cz: float = 0,
    cap=True,
    rot=0.0,
):
    """n-sided prism along Y, bottom at cy."""
    m = Mesh()
    ring = [
        (
            cx + radius * math.cos(rot + 2 * math.pi * i / n),
            cz + radius * math.sin(rot + 2 * math.pi * i / n),
        )
        for i in range(n)
    ]
    for i in range(n):
        (xa, za), (xb, zb) = ring[i], ring[(i + 1) % n]
        # ring goes CCW seen from +Y, so outward quad is a->b bottom then b->a top ... check winding:
        m.poly([(xb, cy, zb), (xa, cy, za), (xa, cy + height, za), (xb, cy + height, zb)], color)
    if cap:
        m.poly([(x, cy + height, z) for x, z in ring][::-1], top or color)
        m.poly([(x, cy, z) for x, z in ring], color)
    return m


def wedge(x0, y0, z0, x1, y1, z1, color):
    """Right-angle wedge: full height at z0, zero height at z1 (a ramp sloping toward +Z)."""
    m = Mesh()
    m.poly([(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)], color)  # bottom
    m.poly([(x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0)], color)  # back (vertical)
    m.poly([(x0, y0, z1), (x1, y0, z1), (x1, y1, z0), (x0, y1, z0)], color)  # slope
    m.poly([(x0, y0, z0), (x0, y0, z1), (x0, y1, z0)], color)  # -X
    m.poly([(x1, y0, z1), (x1, y0, z0), (x1, y1, z0)], color)  # +X
    return m


# --------------------------------------------------------------------------- the kit
KIT = {}  # name -> dict(category, mesh, size, collider, notes, attach, context, light)

# Where a spawnable obstacle may appear (M3.6): any chunk, or only indoor / outdoor ones.
CONTEXTS = ("any", "indoor", "outdoor")
# The parts of a room's envelope json2chunk.py measures daylight through (M4.10): the floor is the
# footprint a ceiling is compared with, a ceiling or wall piece closes its own area.
ENVELOPE_PARTS = ("floor", "ceiling", "wall")


def box_note(collider, lo, hi):
    """A box collider's note with the size the game uses: the mesh's own bounds, to the
    centimetre. A hand-typed `box WxHxD` drifts from the mesh; any remark after it is kept."""
    remark = re.sub(r"^box\s*[\d.x]*\s*", "", collider)
    size = "x".join(f"{round(float(b - a), 2):g}" for a, b in zip(lo, hi, strict=True))
    return f"box {size}" + (f" {remark}" if remark else "")


def register(
    name,
    category,
    mesh,
    collider=None,
    notes="",
    attach=None,
    instanced=True,
    context=None,
    light=None,
    envelope=None,
):
    """Adds an asset to KIT. `context` (any, indoor, outdoor) makes it a spawnable one-lane
    obstacle; `light` is dict(offset=(x, y, z), color=(r, g, b), radius=m) for a lamp or a
    screen; `envelope` is dict(part=floor|ceiling|wall, open=0..1) for a piece of a room's
    shell, `open` the share of outside light it lets through (a wall 0, a glass wall 1)."""
    if context is not None and context not in CONTEXTS:
        raise ValueError(f"{name}: bad context {context!r}")
    if envelope is not None and (
        set(envelope) != {"part", "open"}
        or envelope["part"] not in ENVELOPE_PARTS
        or not 0.0 <= envelope["open"] <= 1.0
    ):
        raise ValueError(f"{name}: bad envelope {envelope!r}")
    if light is not None and (
        set(light) != {"offset", "color", "radius"}
        or len(light["offset"]) != 3
        or len(light["color"]) != 3
        or any(c < 0 for c in light["color"])
        or light["radius"] <= 0
    ):
        raise ValueError(f"{name}: bad light {light!r}")
    lo, hi = mesh.bounds()
    if collider is not None and collider.startswith("box"):
        collider = box_note(collider, lo, hi)
    KIT[name] = dict(
        category=category,
        mesh=mesh,
        bounds_min=[round(float(v), 3) for v in lo],
        bounds_max=[round(float(v), 3) for v in hi],
        collider=collider,
        notes=notes,
        attach=attach or {},
        instanced=instanced,
        context=context,
        light=light,
        envelope=envelope,
    )


def build_kit():
    # ---------------- ARCHITECTURE (2 m grid) ----------------
    m = box(-1, -0.1, -1, 1, 0, 1, "tile_light", top="tile_light")
    register(
        "floor_tile_a",
        "architecture",
        m,
        notes="2x2 m. Alternate with floor_tile_b for a checker.",
        envelope=dict(part="floor", open=0.0),
    )
    m = box(-1, -0.1, -1, 1, 0, 1, "tile_dark", top="tile_dark")
    register("floor_tile_b", "architecture", m, envelope=dict(part="floor", open=0.0))

    # wall: 2 wide, 3 high, 0.2 thick; "front" (track side) faces +X when placed at x = -W; rotate for the other side.
    m = Mesh()
    m.add(box(-1, 0, -0.1, 1, 3.0, 0.1, "cream"))
    m.add(box(-1, 0, -0.12, 1, 0.15, 0.12, "charcoal"))  # baseboard
    m.add(box(-1, 2.85, -0.12, 1, 3.0, 0.12, "warm_gray"))  # cornice strip
    register(
        "wall",
        "architecture",
        m,
        collider="none (outside track)",
        notes="2x3 m panel, lies in the XY plane; rotate 90° about Y for side walls.",
        envelope=dict(part="wall", open=0.0),
    )

    m = Mesh()  # wall with window
    m.add(box(-1, 0, -0.1, 1, 0.9, 0.1, "cream"))
    m.add(box(-1, 2.3, -0.1, 1, 3.0, 0.1, "cream"))
    m.add(box(-1, 0.9, -0.1, -0.85, 2.3, 0.1, "cream"))
    m.add(box(0.85, 0.9, -0.1, 1, 2.3, 0.1, "cream"))
    # The pane is glass (M4.12): blended over the sky behind the wall, not a glowing panel.
    m.add(box(-0.85, 0.9, -0.02, 0.85, 2.3, 0.02, "glass"))
    m.add(box(-0.85, 0.9, -0.06, 0.85, 0.95, 0.06, "charcoal"))  # frame
    m.add(box(-0.85, 2.25, -0.06, 0.85, 2.3, 0.06, "charcoal"))
    m.add(box(-0.85, 0.9, -0.06, -0.8, 2.3, 0.06, "charcoal"))
    m.add(box(0.8, 0.9, -0.06, 0.85, 2.3, 0.06, "charcoal"))
    m.add(box(-1, 0, -0.12, 1, 0.15, 0.12, "charcoal"))
    register(
        "wall_window",
        "architecture",
        m,
        notes="Same footprint as wall.",
        envelope=dict(part="wall", open=0.4),  # the pane is under half of the panel
    )

    m = Mesh()  # pillar with gold Thai band
    m.add(box(-0.25, 0, -0.25, 0.25, 3.0, 0.25, "concrete"))
    m.add(box(-0.3, 2.6, -0.3, 0.3, 2.8, 0.3, "gold"))
    m.add(box(-0.3, 0, -0.3, 0.3, 0.2, 0.3, "charcoal"))
    register(
        "pillar",
        "architecture",
        m,
        collider="box 0.5x3x0.5 (if placed in a lane)",
        notes="Square pillar. Gold band = Thai accent, keep it on every pillar.",
    )

    m = Mesh()  # door (frame + 2 panels)
    m.add(box(-1, 0, -0.12, -0.9, 2.6, 0.12, "wood_dark"))
    m.add(box(0.9, 0, -0.12, 1, 2.6, 0.12, "wood_dark"))
    m.add(box(-1, 2.5, -0.12, 1, 2.6, 0.12, "wood_dark"))
    m.add(box(-0.9, 0, -0.04, -0.02, 2.5, 0.04, "wood"))
    m.add(box(0.02, 0, -0.04, 0.9, 2.5, 0.04, "wood"))
    m.add(box(-0.7, 1.3, -0.07, -0.2, 1.8, 0.07, "screen_dark"))  # small windows
    m.add(box(0.2, 1.3, -0.07, 0.7, 1.8, 0.07, "screen_dark"))
    m.add(box(-1, 2.6, -0.12, 1, 3.0, 0.12, "cream"))  # fill to ceiling
    register(
        "door",
        "architecture",
        m,
        notes="Drop-in replacement for a wall panel.",
        envelope=dict(part="wall", open=0.0),
    )

    m = Mesh()  # stairs 2 wide, 4 steps, +1 m over 2 m
    for i in range(4):  # step 0 at z in [-0.5, 0], rising toward -Z
        m.add(box(-1, 0, -0.5 * (i + 1), 1, 0.25 * (i + 1), -0.5 * i, "concrete", top="warm_gray"))
        m.add(
            box(
                -1,
                0.25 * (i + 1),
                -0.5 * i - 0.06,
                1,
                0.25 * (i + 1) + 0.015,
                -0.5 * i,
                "hazard_yel",
            )
        )  # nosing
    register(
        "stairs",
        "architecture",
        m,
        collider="ramp y = 0.5*(-z) over z in [0,-2]",
        notes="Rises toward -Z. Pivot at bottom-centre of the first step.",
    )

    m = box(-1, 0, -0.1, 1, 0.2, 0.1, "charcoal")
    register(
        "ceiling_beam",
        "architecture",
        m,
        notes="2 m segment hanging under the ceiling: place at y=2.8 (not 3.0, or it z-fights the ceiling tiles). Instance across the width.",
    )

    m = box(-1, 0, -1, 1, 0.1, 1, "charcoal", bottom="cream")  # M3.11: a light ceiling
    register(
        "ceiling_tile",
        "architecture",
        m,
        notes="2x2 m, place at y=3.0 (underside is what the player sees).",
        envelope=dict(part="ceiling", open=0.0),
    )

    m = Mesh()  # fluorescent strip light
    m.add(box(-0.6, -0.08, -0.15, 0.6, 0, 0.15, "silver", bottom="white"))
    m.add(box(-0.55, -0.1, -0.1, 0.55, -0.08, 0.1, "white"))
    register(
        "ceiling_light",
        "architecture",
        m,
        notes="Hangs from the ceiling: pivot at the ceiling contact point, place at y=3.0. Make 'white' emissive in your shader.",
        light=dict(offset=(0, -0.1, 0), color=(0.84, 0.8, 0.71), radius=5),
    )

    m = Mesh()  # Thai gable trim (lamyong-style)
    m.poly([(-1, 0, 0.05), (1, 0, 0.05), (0, 0.6, 0.05)], "thai_red")
    m.poly([(1, 0, -0.05), (-1, 0, -0.05), (0, 0.6, -0.05)], "thai_red")
    m.poly([(-1, 0, -0.05), (-1, 0, 0.05), (0, 0.6, 0.05), (0, 0.6, -0.05)], "thai_red")
    m.poly([(0, 0.6, -0.05), (0, 0.6, 0.05), (1, 0, 0.05), (1, 0, -0.05)], "thai_red")
    m.poly([(1, 0, -0.05), (1, 0, 0.05), (-1, 0, 0.05), (-1, 0, -0.05)], "thai_red")
    m.add(box(-0.08, 0.55, -0.06, 0.08, 0.95, 0.06, "gold"))  # finial (chofa)
    m.add(box(-1.05, -0.05, -0.06, 1.05, 0.05, 0.06, "gold"))  # gold base line
    register(
        "thai_gable",
        "architecture",
        m,
        notes="Decorative. Sits on top of a door or wall panel (y=3.0) to Thai-ify an entrance.",
    )

    # ---------------- LAB PROPS ----------------
    m = Mesh()  # desk 1.6 x 0.75 x 0.8
    m.add(box(-0.8, 0.7, -0.4, 0.8, 0.75, 0.4, "sign_white"))  # M3.11: the cluster's white desks
    m.add(box(-0.78, 0, -0.35, -0.72, 0.7, 0.35, "charcoal"))
    m.add(box(0.72, 0, -0.35, 0.78, 0.7, 0.35, "charcoal"))
    m.add(box(-0.72, 0.1, -0.3, 0.72, 0.16, -0.25, "charcoal"))  # rear brace / cable tray
    register(
        "desk",
        "props",
        m,
        collider="box 1.6x0.75x0.8",
        notes="Front edge faces +Z. Pair with imac + chair.",
    )

    m = Mesh()  # iMac-style monitor
    m.add(box(-0.14, 0, -0.08, 0.14, 0.01, 0.08, "silver"))  # foot
    m.add(box(-0.03, 0.01, -0.02, 0.03, 0.22, 0.02, "silver"))  # stand
    screen = Mesh()
    screen.add(box(-0.3, 0, -0.015, 0.3, 0.4, 0.015, "silver"))
    screen.add(box(-0.27, 0.06, 0.012, 0.27, 0.37, 0.02, "screen_glow"))
    screen.add(box(-0.27, 0.03, 0.012, 0.27, 0.06, 0.02, "black"))  # chin
    m.add(screen, T(0, 0.14, 0) @ RX(-10))  # tilt back 10°
    register(
        "imac",
        "props",
        m,
        collider="none (sits on desk)",
        notes="Screen faces +Z. Place at y=0.75 on a desk.",
        light=dict(offset=(0, 0.35, 0.05), color=(0.2, 0.35, 0.36), radius=1.5),
    )

    m = Mesh()  # office chair
    m.add(prism(6, 0.28, 0.04, "chair_black", cy=0.0))  # base
    m.add(box(-0.03, 0.04, -0.03, 0.03, 0.42, 0.03, "silver"))  # column
    m.add(box(-0.24, 0.42, -0.24, 0.24, 0.5, 0.24, "chair_blue"))  # seat
    m.add(box(-0.22, 0.5, -0.24, 0.22, 0.95, -0.18, "chair_blue"))  # back
    m.add(box(-0.26, 0.6, -0.1, -0.22, 0.65, 0.2, "chair_black"))  # armrests
    m.add(box(0.22, 0.6, -0.1, 0.26, 0.65, 0.2, "chair_black"))
    register("chair", "props", m, collider="box 0.5x0.95x0.5", notes="Faces +Z (back at -Z).")

    m = Mesh()  # plant
    m.add(prism(6, 0.22, 0.32, "terracotta", top="wood_dark", rot=math.pi / 6))
    m.add(box(-0.04, 0.32, -0.04, 0.04, 0.75, 0.04, "wood_dark"))
    for ang, h in ((0, 0.75), (120, 0.6), (240, 0.68)):
        leaf = box(-0.06, 0, -0.03, 0.42, 0.08, 0.03, "leaf", top="leaf_dark")
        m.add(leaf, T(0, h, 0) @ RY(ang) @ RZ(25))
    m.add(box(-0.18, 0.78, -0.18, 0.18, 1.05, 0.18, "leaf", top="leaf_dark"))
    register(
        "plant",
        "props",
        m,
        collider="cylinder r=0.25 h=1.05",
        notes="Decorative; fine as a lane obstacle too.",
    )

    m = Mesh()  # standing sign (42 style)
    m.add(box(-0.3, 0, -0.08, 0.3, 0.05, 0.08, "charcoal"))
    m.add(box(-0.03, 0.05, -0.03, 0.03, 1.4, 0.03, "charcoal"))
    m.add(box(-0.45, 1.4, -0.03, 0.45, 2.0, 0.03, "navy"))
    m.add(box(-0.4, 1.45, 0.03, 0.4, 1.95, 0.04, "sign_white"))
    from kit_concept import logo_42  # here, not at the top: kit_concept imports this module

    m.add(logo_42("navy", 0, 1.55, 0.05, h=0.3, t=0.01))  # the official logo, 1 cm proud
    register("sign", "props", m, collider="box 0.9x2x0.2", notes="Faces +Z.")

    m = Mesh()  # locker 0.4 x 1.8 x 0.5
    m.add(box(-0.2, 0, -0.25, 0.2, 1.8, 0.25, "jade"))
    m.add(box(-0.17, 0.05, 0.25, 0.17, 1.75, 0.27, "jade"))  # door
    m.add(box(0.1, 0.9, 0.27, 0.14, 1.05, 0.29, "silver"))  # handle
    m.add(box(-0.12, 1.5, 0.27, 0.12, 1.55, 0.28, "charcoal"))  # vents
    m.add(box(-0.12, 1.4, 0.27, 0.12, 1.45, 0.28, "charcoal"))
    register(
        "locker",
        "props",
        m,
        collider="box 0.4x1.8x0.5",
        notes="Line up against walls. Jade = Thai accent color.",
    )

    m = Mesh()  # spirit house (san phra phum) - Thai accent
    m.add(box(-0.08, 0, -0.08, 0.08, 1.1, 0.08, "concrete"))  # pedestal column
    m.add(box(-0.25, 1.1, -0.25, 0.25, 1.16, 0.25, "concrete"))  # platform
    m.add(box(-0.2, 1.16, -0.2, 0.2, 1.5, 0.2, "thai_red"))  # house body
    m.add(box(-0.1, 1.2, 0.2, 0.1, 1.42, 0.22, "gold"))  # door
    roof = Mesh()
    roof.add(wedge(-0.26, 0, -0.26, 0.26, 0.22, 0.0, "gold"))  # two slopes meeting at ridge
    roof.add(wedge(-0.26, 0, -0.26, 0.26, 0.22, 0.0, "gold"), RY(180))
    m.add(roof, T(0, 1.5, 0))
    m.add(box(-0.03, 1.72, -0.03, 0.03, 1.95, 0.03, "gold"))  # spire
    register(
        "spirit_house",
        "props",
        m,
        collider="box 0.5x1.95x0.5",
        notes="Thai spirit house on a pedestal. One per 'entrance' chunk, never in a lane.",
    )

    # ---------------- OBSTACLES (fit one lane = 2 m, or span lanes) ----------------
    m = Mesh()  # crate: a hurdle (M3.9), 1.0 m top, 0.6 m deep: body + 12 edge bands
    m.add(box(-0.5, 0, -0.29, 0.5, 1.0, 0.29, "wood"))
    b, ox, oz = 0.08, 0.51, 0.3  # band width, band outer extents
    for x in (-ox, ox - b):
        for z in (-oz, oz - b):
            m.add(box(x, 0, z, x + b, 1.0, z + b, "wood_dark"))  # 4 vertical edges
    for y in (0, 1.0 - b):
        for z in (-oz, oz - b):
            m.add(box(-ox, y, z, ox, y + b, z + b, "wood_dark"))  # 4 edges along X
        for x in (-ox, ox - b):
            m.add(box(x, y, -oz, x + b, y + b, oz, "wood_dark"))  # 4 edges along Z
    register(
        "crate",
        "obstacles",
        m,
        collider="box 1x1x0.6",
        notes="Hurdle (1.0 m): jump over. One lane.",
        context="any",
    )

    m = Mesh()  # barrier: 1.8 wide, 1.0 high, striped
    m.add(box(-0.85, 0, -0.2, -0.75, 1.0, 0.2, "charcoal"))
    m.add(box(0.75, 0, -0.2, 0.85, 1.0, 0.2, "charcoal"))
    m.add(box(-0.9, 0, -0.3, -0.7, 0.05, 0.3, "charcoal"))
    m.add(box(0.7, 0, -0.3, 0.9, 0.05, 0.3, "charcoal"))
    for i in range(6):
        col = "hazard_yel" if i % 2 == 0 else "hazard_blk"
        m.add(box(-0.9 + i * 0.3, 0.55, -0.06, -0.6 + i * 0.3, 0.95, 0.06, col))
    register(
        "barrier",
        "obstacles",
        m,
        collider="box 1.8x1x0.6",
        notes="Hurdle (1.0 m): jump over or change lane. One lane wide.",
        context="any",
    )

    m = Mesh()  # chair stack: a dodge (M3.9), 1.8 m top
    chair = KIT["chair"]["mesh"]
    for i in range(3):
        m.add(chair, T(0, i * 0.425, 0) @ RY(i * 20))
    register(
        "chair_stack",
        "obstacles",
        m,
        collider="box 0.7x1.8x0.7",
        notes="Dodge (1.8 m): too tall to jump, forces a lane change.",
        context="indoor",
    )

    m = Mesh()  # low bar (cable tray) across two lanes: scenery since M3.7e, not spawned
    m.add(box(-1.9, 0, -0.1, -1.8, 0.45, 0.1, "charcoal"))
    m.add(box(1.8, 0, -0.1, 1.9, 0.45, 0.1, "charcoal"))
    m.add(box(-1.9, 0.35, -0.15, 1.9, 0.45, 0.15, "saffron"))
    register(
        "low_bar",
        "obstacles",
        m,
        collider="box 3.8x0.45x0.3",
        notes="Spans two lanes. Not an obstacle: patterns are one-lane pieces (M3.7e); place it off the lanes.",
    )

    # ---------------- CHARACTER (rigid parts, pivot at joint) ----------------
    # Proportions: total ~1.7 m, slightly big head (stylized).  All parts face +Z.
    m = Mesh()
    m.add(box(-0.18, 0, -0.17, 0.18, 0.34, 0.17, "skin"))  # head: pivot at neck (bottom)
    m.add(box(-0.19, 0.22, -0.18, 0.19, 0.36, 0.18, "hair"))  # hair cap
    m.add(box(-0.19, 0.16, -0.18, 0.19, 0.24, 0.0, "hair"))  # hair back
    m.add(box(-0.1, 0.17, 0.17, -0.05, 0.21, 0.18, "hair"))  # eyes
    m.add(box(0.05, 0.17, 0.17, 0.1, 0.21, 0.18, "hair"))
    register(
        "char_head",
        "character",
        m,
        instanced=False,
        notes="Pivot = neck. Attach at torso.attach.neck.",
    )

    m = Mesh()
    m.add(box(-0.24, 0, -0.14, 0.24, 0.58, 0.14, "shirt"))  # torso: pivot at hip centre
    m.add(box(-0.1, 0.5, 0.14, 0.1, 0.58, 0.15, "white"))  # collar/42 badge
    m.add(box(-0.06, 0.28, 0.14, 0.06, 0.4, 0.15, "white"))
    m.add(box(-0.08, 0, -0.14, 0.08, 0.6, 0.14, "shirt"))
    m.add(box(-0.1, 0.58, -0.08, 0.1, 0.64, 0.08, "skin"))  # neck
    register(
        "char_torso",
        "character",
        m,
        instanced=False,
        attach=dict(
            neck=[0, 0.64, 0],
            shoulder_l=[-0.3, 0.52, 0],
            shoulder_r=[0.3, 0.52, 0],
            hip_l=[-0.13, 0, 0],
            hip_r=[0.13, 0, 0],
        ),
        notes="Root part. Place at y=0.78 (leg length) for the standing pose.",
    )

    m = Mesh()
    m.add(
        box(-0.075, -0.3, -0.08, 0.075, 0, 0.08, "shirt")
    )  # sleeve: pivot at shoulder, hangs down -Y
    m.add(box(-0.065, -0.52, -0.07, 0.065, -0.3, 0.07, "skin"))  # forearm
    m.add(box(-0.075, -0.6, -0.08, 0.075, -0.52, 0.08, "skin"))  # hand
    register(
        "char_arm",
        "character",
        m,
        instanced=False,
        notes="Pivot = shoulder. Mirror in X for the left arm (or just reuse; it's symmetric).",
    )

    m = Mesh()
    m.add(box(-0.1, -0.72, -0.1, 0.1, 0, 0.1, "pants"))  # leg: pivot at hip, hangs -Y
    m.add(box(-0.1, -0.78, -0.1, 0.1, -0.66, 0.16, "shoes"))  # shoe
    register(
        "char_leg",
        "character",
        m,
        instanced=False,
        notes="Pivot = hip. Leg length 0.78 m => torso root at y=0.78 when standing.",
    )

    # ---------------- COLLECTIBLE ----------------
    m = Mesh()
    m.add(prism(8, 0.3, 0.06, "coin", rot=math.pi / 8).transformed(T(0, -0.03, 0) @ RX(90)))
    m.add(box(-0.12, -0.12, -0.04, -0.04, 0.12, 0.04, "gold"))  # tiny "42" notch to catch light
    m.add(box(0.04, -0.12, -0.04, 0.12, 0.12, 0.04, "gold"))
    register(
        "coin",
        "collectibles",
        m,
        collider="sphere r=0.3",
        notes="Pivot = centre (hover at y≈1.0 and spin about Y).",
    )

    # ---------------- v0.2: pieces from the concept board ----------------
    from kit_concept import build_concept_kit

    build_concept_kit()

    # ---------------- M3.9-M3.11: pieces from the campus photos ----------------
    from kit_campus import build_campus_kit

    build_campus_kit()

    # ---------------- M4.13: the runner v3, from the concept sheet's character ----------------
    from kit_runner import build_runner_kit

    build_runner_kit()


# --------------------------------------------------------------------------- export
def export():
    os.makedirs(os.path.join(OUT, "models"), exist_ok=True)
    build_kit()
    write_palette(os.path.join(OUT, "palette.png"))
    write_emissive_light_mask(os.path.join(OUT, "emissive_light_mask.png"))
    # The .mtl sits next to the meshes (OBJ resolves mtllib relative to itself); the PNG stays
    # at the asset root for the game, hence the ../ in map_Kd.
    with open(os.path.join(OUT, "models", "palette.mtl"), "w") as f:
        f.write("newmtl palette\nKa 1 1 1\nKd 1 1 1\nKs 0 0 0\nmap_Kd ../palette.png\n")
        # The blended faces of a mesh: the same texture, dissolved for Blender's preview. The
        # game takes the opacity from the mask, not from `d`.
        f.write(
            f"\nnewmtl {BLENDED_MATERIAL}\nKa 1 1 1\nKd 1 1 1\nKs 0 0 0\n"
            f"d {max(OPACITY.values()):g}\nmap_Kd ../palette.png\n"
        )
    manifest: dict[str, Any] = dict(
        units="metres",
        up="Y",
        forward="-Z",
        lanes=[-2.0, 0.0, 2.0],
        lane_width=2.0,
        chunk_length=12.0,
        wall_height=3.0,
        palette=dict(
            file="palette.png",
            emissive_light_mask="emissive_light_mask.png",
            emissive=sorted(EMISSIVE),
            opacity=dict(sorted(OPACITY.items())),
            blended_material=BLENDED_MATERIAL,
            cols=PALETTE_COLS,
            rows=PALETTE_ROWS,
            swatches={
                k: dict(col=c, row=r, rgb=rgb, uv=swatch_uv(k))
                for k, (c, r, rgb) in PALETTE.items()
            },
        ),
        assets={},
    )
    for name, a in KIT.items():
        nv, nf = a["mesh"].write_obj(os.path.join(OUT, "models", name + ".obj"), name)
        size = [round(b - a_, 3) for a_, b in zip(a["bounds_min"], a["bounds_max"], strict=True)]
        entry: dict[str, Any] = dict(
            file="models/" + name + ".obj",
            category=a["category"],
            verts=nv,
            tris=nf,
            size=size,
            bounds_min=a["bounds_min"],
            bounds_max=a["bounds_max"],
            collider=a["collider"],
        )
        if a["context"] is not None:  # a spawnable obstacle (M3.6); json2kit.py reads it
            entry["context"] = a["context"]
        if a["envelope"] is not None:  # a piece of a room's shell (M4.10); json2chunk.py reads it
            entry["envelope"] = dict(part=a["envelope"]["part"], open=float(a["envelope"]["open"]))
        if a["light"] is not None:  # a point light (M3.7c); json2kit.py reads it too
            entry["light"] = dict(
                offset=[float(v) for v in a["light"]["offset"]],
                color=[float(v) for v in a["light"]["color"]],
                radius=float(a["light"]["radius"]),
            )
        entry.update(attach=a["attach"], instanced=a["instanced"], notes=a["notes"])
        manifest["assets"][name] = entry
        print(f"{name:14s} {a['category']:13s} {nv:4d} v {nf:4d} tris  size {size}")
    with open(os.path.join(OUT, "kit.json"), "w") as f:
        f.write(dump_json(manifest) + "\n")
    return manifest


def dump_json(data: Any) -> str:
    """json.dumps with indent 2, but a list of scalars stays on one line: `[-2.0, 0.0, 2.0]`."""
    text = json.dumps(data, indent=2)
    scalar = r"-?[0-9.eE+-]+|true|false|null|\"[^\"\n]*\""
    flat = re.compile(r"\[\n\s+((?:(?:" + scalar + r"),\n\s+)*(?:" + scalar + r"))\n\s+\]")
    return flat.sub(lambda m: "[" + re.sub(r",\n\s+", ", ", m.group(1)) + "]", text)


if __name__ == "__main__":
    import kitgen  # run inside the importable module so kit_concept shares KIT

    kitgen.export()
