"""
The core of the kit generator: the palette and its two PNGs, the transforms, the Mesh class
with its OBJ writer, the primitives, and the KIT registry that register() fills.

The meshes are grid-snapped and low-poly, and their UVs point at swatches of a single palette
PNG (palette.png). The piece modules (kit_base.py, kit_concept.py, kit_campus.py, kit_runner.py,
kit_kitten.py) build meshes from these and register them; kitgen.py exports what is registered.
This module imports none of them.

Conventions (match them in your engine):
  * 1 unit = 1 metre, Y up, right-handed, OpenGL front face = CCW.
  * Track runs along -Z (player runs toward -Z).  X is lateral: lanes at -2, 0, +2.
  * Pivot = (0, 0, 0) at the bottom-centre of every prop, except character limbs
    whose pivot sits at the joint so you can rotate them in code.
  * Triangulated faces, flat normals, "v/vt/vn" indices, one object per file.
"""

import math
import re

import numpy as np
from PIL import Image

from common import CONTEXTS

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
# name -> what register() kept: the mesh, its bounds and the asset's kit.json columns.
# In registration order, which is the order of kit.json's assets.
KIT = {}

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
