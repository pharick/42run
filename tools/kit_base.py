"""
The base kit (v0.1): the architecture on the 2 m grid, the lab props, the first obstacles and
the coin.
Built first by kitgen.build_kit(); the other piece modules add to it. The sign's logo is
kit_concept's logo_42(), the one thing here that comes from another piece module.
"""

import math

from kit_concept import logo_42
from kit_core import KIT, RX, RY, RZ, Mesh, T, box, prism, register, wedge


def build_base_kit():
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

    # ---------------- COLLECTIBLE ----------------
    # 0.44 m across: the first coin was 0.55 m, as wide as the runner's head, and a line of
    # them hid the track. The pickup sphere keeps its 0.3 m, so a coin is as easy to take.
    k = 0.8
    m = Mesh()
    m.add(
        prism(8, 0.3 * k, 0.06 * k, "coin", rot=math.pi / 8).transformed(
            T(0, -0.03 * k, 0) @ RX(90)
        )
    )
    # tiny "42" notch to catch light
    m.add(box(-0.12 * k, -0.12 * k, -0.04 * k, -0.04 * k, 0.12 * k, 0.04 * k, "gold"))
    m.add(box(0.04 * k, -0.12 * k, -0.04 * k, 0.12 * k, 0.12 * k, 0.04 * k, "gold"))
    register(
        "coin",
        "collectibles",
        m,
        collider="sphere r=0.3",
        notes="Pivot = centre (hover at y≈1.0 and spin about Y). 0.44 m across; the pickup sphere is wider.",
    )
