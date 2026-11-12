"""
Assets from the campus photos (M3.9 obstacle taxonomy, M3.10 campus chunks, M3.11 vivid pass).
Imported by kitgen.build_kit() after the concept-board kit.

Every spawnable obstacle sits in one of the M3.9 height bands, so it reads at a glance:
  hop     top 0.5 m, at most 1.0 m deep   (jump, forgiving)
  hurdle  top 1.0 m, at most 0.6 m deep   (jump, exact)
  dodge   top 1.8 m or more               (change lane)
json2kit.py --check enforces the bands. Obstacles face +Z (toward the runner).
"""

import itertools
import math

from kit_concept import digits_42
from kitgen import RX, RY, RZ, Mesh, T, box, prism, register

HOP_TOP = 0.5  # m, M3.9
HURDLE_TOP = 1.0  # m, M3.9
DODGE_MIN_TOP = 1.8  # m, M3.9


def frustum(n, r0, r1, height, color, cy: float = 0.0, top=None, rot=0.0):
    """n-sided truncated cone along Y: radius r0 at cy, r1 at cy + height, both ends capped."""
    m = Mesh()

    def ring(r, y):
        return [
            (r * math.cos(rot + 2 * math.pi * i / n), y, r * math.sin(rot + 2 * math.pi * i / n))
            for i in range(n)
        ]

    lo, hi = ring(r0, cy), ring(r1, cy + height)
    for i in range(n):
        j = (i + 1) % n
        m.poly([lo[j], lo[i], hi[i], hi[j]], color)
    m.poly(hi[::-1], top or color)
    m.poly(lo, color)
    return m


def stripes(x0, x1, y0, y1, z0, z1, colors, count):
    """A bar along X from x0 to x1 painted in `count` alternating bands of `colors`."""
    m = Mesh()
    step = (x1 - x0) / count
    for i in range(count):
        m.add(box(x0 + i * step, y0, z0, x0 + (i + 1) * step, y1, z1, colors[i % len(colors)]))
    return m


def wheel(radius, width, cx, cy, cz):
    """A wheel spinning about X: an 8-sided tyre with a silver hub, centred at (cx, cy, cz)."""
    m = Mesh()
    tyre = prism(8, radius, width, "charcoal", rot=math.pi / 8, cy=-width / 2)
    hub = prism(8, radius * 0.45, width + 0.02, "silver", rot=math.pi / 8, cy=-width / 2 - 0.01)
    m.add(tyre, T(cx, cy, cz) @ RZ(90))
    m.add(hub, T(cx, cy, cz) @ RZ(90))
    return m


def build_campus_kit():
    build_obstacles()
    build_skybridge()
    build_arcade()
    build_parking()
    build_lobby()
    build_vivid()


# ============================================================ OBSTACLES (M3.9 bands)
def build_obstacles():
    m = Mesh()  # two traffic cones and a striped bar: a hop
    for x in (-0.65, 0.65):
        m.add(box(x - 0.18, 0, -0.18, x + 0.18, 0.04, 0.18, "charcoal"))
        m.add(frustum(8, 0.15, 0.11, 0.14, "saffron", cy=0.04, rot=math.pi / 8).transformed(T(x)))
        m.add(frustum(8, 0.11, 0.08, 0.1, "sign_white", cy=0.18, rot=math.pi / 8).transformed(T(x)))
        m.add(frustum(8, 0.08, 0.03, 0.14, "saffron", cy=0.28, rot=math.pi / 8).transformed(T(x)))
    m.add(stripes(-0.8, 0.8, 0.42, HOP_TOP, -0.04, 0.04, ("thai_red", "sign_white"), 8))
    register(
        "cone_bar",
        "obstacles",
        m,
        collider="box 1.66x0.5x0.36",
        notes="Hop (0.5 m): two cones and a red-white bar, from the campus car park.",
        context="outdoor",
    )

    m = Mesh()  # two lounge poufs: a hop
    for x, col in ((-0.38, "saffron"), (0.38, "teal")):
        m.add(prism(10, 0.32, 0.44, col, cx=x, top=col))
        m.add(prism(10, 0.3, 0.06, "warm_gray", cx=x, cy=0.44))
    register(
        "poufs",
        "obstacles",
        m,
        collider="box 1.4x0.5x0.64",
        notes="Hop (0.5 m): two lounge poufs, orange and teal.",
        context="indoor",
    )

    m = Mesh()  # A-frame road barricade: a hurdle
    for x in (-0.75, 0.75):
        for sgn in (-1, 1):  # legs splay front and back
            leg = box(-0.03, 0, -0.03, 0.03, 0.96, 0.03, "slate")
            m.add(leg, T(x, 0, sgn * 0.12) @ RX(sgn * 8))
    for y0 in (0.5, 0.78):
        m.add(stripes(-0.85, 0.85, y0, y0 + 0.22, -0.03, 0.03, ("thai_red", "sign_white"), 6))
    register(
        "barricade",
        "obstacles",
        m,
        collider="box 1.7x1x0.6",
        notes="Hurdle (1.0 m): red-white road barricade.",
        context="outdoor",
    )

    m = Mesh()  # self-service coffee kiosk: a dodge
    m.add(box(-0.45, 0.08, -0.3, 0.45, 1.86, 0.3, "sign_white"))
    m.add(box(-0.47, 0, -0.32, 0.47, 0.08, 0.32, "charcoal"))  # plinth
    m.add(box(-0.47, 1.86, -0.32, 0.47, 1.9, 0.32, "charcoal"))  # cap
    m.add(box(0.45, 0.1, -0.28, 0.48, 1.84, 0.28, "wood"))  # wood side panel
    m.add(box(-0.32, 0.95, 0.3, 0.32, 1.5, 0.32, "screen_glow"))  # touch screen
    m.add(box(-0.45, 1.58, 0.3, 0.45, 1.64, 0.31, "saffron"))  # orange light strip
    m.add(box(-0.2, 0.55, 0.3, 0.2, 0.75, 0.36, "charcoal"))  # cup bay
    register(
        "kiosk",
        "obstacles",
        m,
        collider="box 0.96x1.9x0.64",
        notes="Dodge (1.9 m): coffee kiosk from the campus lobby. Screen faces +Z.",
        context="indoor",
        light=dict(offset=(0, 1.2, 0.4), color=(0.2, 0.35, 0.36), radius=2.0),
    )

    m = Mesh()  # roll-up banner: a dodge
    m.add(box(-0.45, 0, -0.12, 0.45, 0.08, 0.12, "silver"))  # cassette foot
    m.add(box(-0.42, 0.08, -0.01, 0.42, 2.0, 0.01, "navy"))
    m.add(box(-0.42, 0.08, 0.01, 0.42, 0.5, 0.015, "teal"))  # lower band
    m.add(box(-0.02, 0.08, -0.04, 0.02, 2.0, -0.01, "charcoal"))  # pole
    m.add(digits_42("sign_white", 0, 1.3, 0.035, h=0.42, t=0.02))
    m.add(box(-0.32, 0.95, 0.01, 0.32, 1.05, 0.02, "sign_white"))  # "DISCOVER PISCINE" line
    register(
        "banner_stand",
        "obstacles",
        m,
        collider="box 0.9x2x0.24",
        notes="Dodge (2.0 m): 42 roll-up banner. Faces +Z.",
        context="indoor",
    )

    m = Mesh()  # A-frame drinks menu board: the first outdoor dodge
    tilt = math.radians(10)
    panel_len = (DODGE_MIN_TOP + 0.02) / math.cos(tilt)  # top just over 1.8 m after the tilt
    front = Mesh()
    front.add(box(-0.4, 0, -0.02, 0.4, panel_len, 0.02, "charcoal"))
    front.add(box(-0.36, 0.08, 0.02, 0.36, panel_len - 0.06, 0.03, "sky"))  # poster
    front.add(box(-0.3, 0.9, 0.03, 0.3, 1.4, 0.035, "saffron"))  # drink
    front.add(box(-0.3, 0.4, 0.03, 0.3, 0.75, 0.035, "leaf"))
    front.add(box(-0.3, 1.5, 0.03, 0.3, 1.65, 0.035, "sign_white"))  # headline
    m.add(front, T(0, 0, 0.16) @ RX(-10))
    m.add(box(-0.4, 0, -0.02, 0.4, panel_len, 0.02, "charcoal"), T(0, 0, -0.16) @ RX(10))
    register(
        "menu_board",
        "obstacles",
        m,
        collider="box 0.8x1.8x0.64",
        notes="Dodge (1.8 m): A-frame drinks poster from the food stall arcade. Faces +Z.",
        context="outdoor",
    )


# ============================================================ SKYBRIDGE (sky_walk rework)
def build_skybridge():
    m = Mesh()  # orange truss portal: white column foot, orange post, arched roof rib
    for sgn in (-1, 1):
        x = sgn * 3.55
        m.add(prism(8, 0.2, 1.2, "sign_white", cx=x, rot=math.pi / 8))
        m.add(box(x - 0.12, 1.2, -0.12, x + 0.12, 3.2, 0.12, "saffron"))
        m.add(box(x - 0.12, 0.9, -0.12, x + 0.12, 1.2, 0.12, "saffron"))  # sleeve over the column
    arc = [
        (3.55 * math.cos(a), 3.2 + 1.0 * math.sin(a)) for a in (i * math.pi / 6 for i in range(7))
    ]
    for (xa, ya), (xb, yb) in itertools.pairwise(arc):
        cx, cy = (xa + xb) / 2, (ya + yb) / 2
        length = math.hypot(xb - xa, yb - ya)
        ang = math.degrees(math.atan2(yb - ya, xb - xa))
        rib = box(-length / 2 - 0.06, -0.1, -0.1, length / 2 + 0.06, 0.1, 0.1, "saffron")
        m.add(rib, T(cx, cy, 0) @ RZ(ang))
    register(
        "truss_frame",
        "architecture",
        m,
        collider="none (posts at x = ±3.55, outside the lanes; the arch is overhead)",
        notes="Skybridge portal from the railway bridge: place every 3 m along z at x = 0.",
    )

    m = Mesh()  # translucent arched roof, 2 m along z
    for i in range(6):
        a0, a1 = i * math.pi / 6, (i + 1) * math.pi / 6
        xa, ya = 3.5 * math.cos(a0), 3.32 + 0.95 * math.sin(a0)
        xb, yb = 3.5 * math.cos(a1), 3.32 + 0.95 * math.sin(a1)
        m.poly([(xa, ya, 1), (xa, ya, -1), (xb, yb, -1), (xb, yb, 1)], "glass")  # seen from below
        m.poly(
            [(xb, yb + 0.02, 1), (xb, yb + 0.02, -1), (xa, ya + 0.02, -1), (xa, ya + 0.02, 1)],
            "glass",
        )
    for sgn in (-1, 1):  # opaque eaves: every mesh keeps an opaque part, the renderer draws both
        m.add(box(sgn * 3.5 - 0.08, 3.24, -1, sgn * 3.5 + 0.08, 3.34, 1, "slate"))
    register(
        "bridge_roof",
        "architecture",
        m,
        notes="2 m of the skybridge's translucent arched roof; place at x = 0 every 2 m.",
        envelope=dict(part="ceiling", open=1.0),  # polycarbonate: lets the daylight through
    )

    m = box(-1, -0.1, -1, 1, 0, 1, "slate", top="slate")  # steel checker plate
    for z0 in (-0.75, -0.25, 0.25, 0.75):
        m.add(box(-1, 0, z0 - 0.02, 1, 0.004, z0 + 0.02, "concrete"))
    register(
        "bridge_floor",
        "architecture",
        m,
        notes="2x2 m steel deck of the skybridge (top at y=0).",
        envelope=dict(part="floor", open=0.0),
    )

    m = Mesh()  # louvred bridge parapet, 2 m
    for x0 in (-1.0, 0.94):
        m.add(box(x0, 0, -0.04, x0 + 0.06, 1.15, 0.04, "slate"))
    for i in range(5):
        y0 = 0.15 + i * 0.19
        m.add(box(-1, y0, -0.03, 1, y0 + 0.07, 0.03, "silver"))
    m.add(box(-1, 1.1, -0.05, 1, 1.15, 0.05, "silver"))
    register(
        "louver_rail",
        "architecture",
        m,
        collider="box 2x1.15x0.1",
        notes="Skybridge parapet. Place along the track edges at x = ±3.2, rot_y ±90.",
    )

    m = box(-1, -0.1, -1, 1, 0, 1, "concrete", top="concrete")  # ballast
    for z0 in (-0.7, 0.0, 0.7):
        m.add(box(-0.95, 0, z0 - 0.1, 0.95, 0.08, z0 + 0.1, "wood_dark"))  # sleepers
    for x0 in (-0.72, 0.72):
        m.add(box(x0 - 0.04, 0.08, -1, x0 + 0.04, 0.2, 1, "silver"))  # rails
    register(
        "rail_track",
        "props",
        m,
        notes="2x2 m of railway track; lies about 6 m below the skybridge (y = -6).",
    )

    m = box(-1, -0.1, -1, 1, 0, 1, "leaf", top="leaf")
    register(
        "grass_tile", "props", m, notes="2x2 m of grass, for verges and the ground below a bridge."
    )


# ============================================================ FOOD ARCADE
def build_arcade():
    signs = (("a", "saffron"), ("b", "jade"), ("c", "thai_red"))
    for suffix, sign in signs:
        m = Mesh()  # shop front, 2 m wide, 3 m high, in the XY plane, front +Z
        m.add(box(-1, 0, -0.1, 1, 1.0, 0.1, "cream"))  # counter wall
        m.add(box(-1, 0.85, 0.1, 1, 1.0, 0.25, "warm_gray"))  # counter top
        m.add(box(-0.95, 1.0, -0.02, 0.95, 2.25, 0.02, "screen_dark"))  # shop window
        for x0 in (-1.0, 0.95):
            m.add(box(x0, 1.0, -0.06, x0 + 0.05, 2.25, 0.06, "charcoal"))
        m.add(box(-1, 2.25, -0.1, 1, 3.0, 0.15, sign))  # sign band
        m.add(box(-0.7, 2.45, 0.15, 0.3, 2.8, 0.17, "sign_white"))  # lettering block
        m.add(box(0.45, 2.4, 0.15, 0.8, 2.85, 0.17, "gold"))  # logo
        register(
            f"stall_front_{suffix}",
            "architecture",
            m,
            notes="Food stall front, same footprint as wall; three sign colours (a, b, c).",
            envelope=dict(part="wall", open=0.0),
        )

    m = Mesh()  # green garden fence, 2 m, 1 m high
    for x0 in (-1.0, 0.95):
        m.add(box(x0, 0, -0.04, x0 + 0.05, 1.0, 0.04, "leaf_dark"))
    m.add(box(-1, 0.94, -0.04, 1, 1.0, 0.04, "leaf_dark"))
    m.add(box(-1, 0.1, -0.03, 1, 0.14, 0.03, "leaf_dark"))
    for i in range(9):
        x0 = -0.82 + i * 0.2
        m.add(box(x0, 0.14, -0.015, x0 + 0.03, 0.94, 0.015, "leaf_dark"))
    register(
        "garden_rail",
        "architecture",
        m,
        collider="box 2x1x0.08",
        notes="Green garden fence along the open side of the arcade; x = ±3.2, rot_y ±90.",
        envelope=dict(part="wall", open=1.0),
    )

    m = Mesh()  # round white column
    m.add(prism(12, 0.18, 3.0, "sign_white"))
    m.add(prism(12, 0.22, 0.15, "slate"))
    register(
        "column_white",
        "architecture",
        m,
        collider="box 0.44x3x0.44",
        notes="Round white arcade column; never in a lane.",
    )

    m = Mesh()  # red post box
    m.add(box(-0.22, 0, -0.22, 0.22, 0.15, 0.22, "sign_white"))
    m.add(box(-0.18, 0.15, -0.18, 0.18, 1.05, 0.18, "thai_red"))
    m.add(box(-0.22, 1.05, -0.22, 0.22, 1.12, 0.22, "thai_red"))
    m.add(box(-0.12, 0.8, 0.18, 0.12, 0.84, 0.2, "charcoal"))  # slot
    m.add(box(-0.1, 0.45, 0.18, 0.1, 0.65, 0.2, "sign_white"))  # plate
    register(
        "postbox",
        "props",
        m,
        collider="box 0.44x1.12x0.44",
        notes="Thai red post box from the painted avenue; scenery, never in a lane.",
    )


# ============================================================ PARKING
def build_parking():
    m = box(-1, -0.1, -1, 1, 0, 1, "slate", top="slate")
    register(
        "floor_asphalt",
        "architecture",
        m,
        notes="2x2 m asphalt.",
        envelope=dict(part="floor", open=0.0),
    )
    m = box(-1, -0.1, -1, 1, 0, 1, "slate", top="slate")
    m.add(box(-0.08, 0, -1, 0.08, 0.004, 1, "hazard_yel"))
    register(
        "floor_asphalt_line",
        "architecture",
        m,
        notes="2x2 m asphalt with a yellow line along z through its centre.",
        envelope=dict(part="floor", open=0.0),
    )

    m = Mesh()  # carport bay: 4 m across x, 2 m along z, slanted roof
    for x0 in (0.0, 3.8):
        for z0 in (-0.9, 0.8):
            m.add(box(x0, 0, z0, x0 + 0.1, 2.4 + 0.1 * (x0 / 3.8), z0 + 0.1, "slate"))
    roof = box(-0.2, 0, -1, 4.2, 0.06, 1, "concrete", bottom="warm_gray")
    m.add(roof, T(0, 2.4, 0) @ RZ(math.degrees(math.atan2(0.1, 4.0))))
    register(
        "carport",
        "props",
        m,
        collider="box 4x2.5x2",
        notes="Car shed bay; its open edge is at local x = 0, place it at x >= 3.6 so it stays off the lanes.",
    )

    for suffix, body in (("silver", "silver"), ("red", "thai_red")):
        m = Mesh()  # sedan, 4.2 m along z, 1.7 m wide
        m.add(box(-0.85, 0.25, -2.1, 0.85, 0.85, 2.1, body))
        m.add(box(-0.78, 0.85, -1.2, 0.78, 1.35, 0.9, body, sides="screen_dark"))  # cabin
        m.add(box(-0.86, 0.45, 2.1, 0.86, 0.6, 2.12, "sign_white"))  # headlights strip
        m.add(box(-0.86, 0.5, -2.12, 0.86, 0.62, -2.1, "thai_red"))  # tail lights
        for x in (-0.8, 0.8):
            for z in (-1.35, 1.35):
                m.add(wheel(0.3, 0.2, x, 0.3, z))
        register(
            f"car_{suffix}",
            "props",
            m,
            collider="box 1.7x1.35x4.2",
            notes="Parked sedan; front at +Z. Scenery beside the lanes only.",
        )

    m = Mesh()  # parked scooter, 1.8 m along z
    m.add(wheel(0.25, 0.12, 0, 0.25, 0.65))
    m.add(wheel(0.25, 0.12, 0, 0.25, -0.65))
    m.add(box(-0.18, 0.3, -0.75, 0.18, 0.7, 0.25, "sign_white"))  # body
    m.add(box(-0.16, 0.7, -0.6, 0.16, 0.8, 0.05, "charcoal"))  # seat
    m.add(box(-0.12, 0.3, 0.25, 0.12, 1.0, 0.45, "thai_red"))  # front shield
    m.add(box(-0.35, 1.0, 0.35, 0.35, 1.05, 0.42, "charcoal"))  # handlebar
    register(
        "scooter",
        "props",
        m,
        collider="box 0.7x1.05x1.8",
        notes="Parked motorbike; a row of them lines the car park. Scenery: 1.05 m tall sits in the M3.9 dead band, never a spawn.",
    )

    m = Mesh()  # red-brick campus block, 6 m wide, 9 m tall, front +Z
    m.add(box(-3, 0, -0.3, 3, 9, 0.3, "terracotta"))
    for row in range(3):
        y0 = 0.9 + row * 3.0
        m.add(box(-3, y0 - 0.25, 0.3, 3, y0 - 0.1, 0.36, "cream"))  # floor band
        for col in range(3):
            x0 = -2.6 + col * 1.9
            m.add(box(x0, y0, 0.3, x0 + 1.4, y0 + 1.6, 0.32, "screen_dark"))  # window
    m.add(box(-3.05, 8.8, -0.35, 3.05, 9.1, 0.4, "cream"))  # roof edge
    register(
        "brick_block",
        "architecture",
        m,
        notes="Backdrop building in red brick with white floor bands; keep at |x| >= 8.",
    )


# ============================================================ GATE LOBBY
def build_lobby():
    m = box(-1, -0.1, -1, 1, 0, 1, "sign_white", top="sign_white")
    m.add(box(-1, 0, -1, 1, 0.002, -0.985, "warm_gray"))  # grout lines
    m.add(box(-1, 0, -1, -0.985, 0.002, 1, "warm_gray"))
    register(
        "floor_gloss",
        "architecture",
        m,
        notes="2x2 m glossy white lobby tile.",
        envelope=dict(part="floor", open=0.0),
    )

    m = Mesh()  # roller shutter wall panel, same footprint as wall
    m.add(box(-1, 0, -0.1, 1, 3.0, 0.1, "cream"))
    m.add(box(-0.9, 0, 0.1, 0.9, 2.4, 0.12, "silver"))
    for i in range(12):
        y0 = 0.1 + i * 0.19
        m.add(box(-0.9, y0, 0.12, 0.9, y0 + 0.04, 0.14, "warm_gray"))  # ribs
    m.add(box(-1, 2.4, 0.1, 1, 2.65, 0.25, "slate"))  # roll box
    register(
        "shutter",
        "architecture",
        m,
        notes="Closed roller shutter in a wall panel; faces +Z.",
        envelope=dict(part="wall", open=0.0),
    )

    m = Mesh()  # EXIT sign, hangs from the ceiling
    m.add(box(-0.01, -0.3, -0.01, 0.01, 0, 0.01, "slate"))
    m.add(box(-0.35, -0.5, -0.04, 0.35, -0.3, 0.04, "jade"))
    m.add(box(-0.25, -0.45, 0.04, 0.2, -0.35, 0.05, "sign_white"))
    register(
        "exit_sign",
        "props",
        m,
        notes="Green EXIT sign; pivot at the ceiling hook, place at y = ceiling height beside the lanes.",
    )


# ============================================================ VIVID PASS (M3.11)
def build_vivid():
    m = box(-1, -0.1, -1, 1, 0, 1, "tile_light", top="tile_light")
    m.add(box(-1, 0, -0.15, 1, 0.003, 0.15, "teal"))
    register(
        "floor_stripe",
        "architecture",
        m,
        notes="2x2 m floor tile with a teal band across x; a row every few metres reads as speed.",
        envelope=dict(part="floor", open=0.0),
    )

    m = box(-1, -0.1, -1, 1, 0, 1, "charcoal", top="charcoal")
    for x, z in ((-0.6, -0.4), (0.3, -0.7), (0.7, 0.2), (-0.2, 0.5), (-0.8, 0.8), (0.4, 0.75)):
        m.add(box(x - 0.025, 0, z - 0.025, x + 0.025, 0.003, z + 0.025, "sign_white"))
    register(
        "floor_cluster",
        "architecture",
        m,
        notes="2x2 m dark speckled cluster floor (the 'starry' floor under the iMacs).",
        envelope=dict(part="floor", open=0.0),
    )

    m = Mesh()  # wall with a teal dado and a saffron line
    m.add(box(-1, 0, -0.1, 1, 3.0, 0.1, "cream"))
    m.add(box(-1, 0, -0.12, 1, 0.15, 0.12, "charcoal"))  # baseboard
    for sgn in (-1, 1):  # both faces, so a turned or mirrored panel (stairs_down) still shows it
        m.add(box(-1, 0.15, 0.1, 1, 1.1, 0.12, "teal").transformed(RY(90 - 90 * sgn)))  # dado
        m.add(box(-1, 1.1, 0.1, 1, 1.16, 0.13, "saffron").transformed(RY(90 - 90 * sgn)))  # line
    m.add(box(-1, 2.85, -0.12, 1, 3.0, 0.12, "warm_gray"))  # cornice
    register(
        "wall_accent",
        "architecture",
        m,
        collider="none (outside track)",
        notes="Wall panel with a teal dado and a saffron line on both faces; same footprint as wall.",
        envelope=dict(part="wall", open=0.0),
    )

    m = Mesh()  # lounge bench, red, blue or orange upholstery
    m.add(box(-0.9, 0, -0.3, 0.9, 0.1, 0.3, "charcoal"))
    m.add(box(-0.9, 0.1, -0.3, 0.9, 0.45, 0.3, "saffron"))
    m.add(box(-0.9, 0.45, -0.3, 0.9, 0.85, -0.12, "saffron"))  # back
    register(
        "lounge_bench",
        "props",
        m,
        collider="box 1.8x0.85x0.6",
        notes="Orange lounge bench, back at -Z. Beside the lanes only.",
    )

    m = Mesh()  # hanging plant shelf / green wall strip
    m.add(box(-1, 0, -0.1, 1, 0.08, 0.15, "wood_dark"))
    for i in range(5):
        x0 = -0.9 + i * 0.4
        m.add(box(x0, 0.08, -0.05, x0 + 0.28, 0.28, 0.12, "terracotta"))
        m.add(box(x0 - 0.04, 0.28, -0.08, x0 + 0.32, 0.55, 0.15, "leaf", top="leaf_dark"))
    register(
        "plant_shelf",
        "props",
        m,
        notes="2 m shelf of potted plants for a wall at y = 1.6; pivot at the shelf's back-bottom.",
    )
