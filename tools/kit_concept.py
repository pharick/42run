"""
Assets added from the 42RUN Bangkok Edition concept board (v0.2).
Imported by kitgen.build_kit() after the base kit.
"""

import math

from kitgen import KIT, RX, RY, RZ, Mesh, T, box, prism, register, wedge


def digits_42(color, x=0.0, y=0.0, z=0.0, h=0.5, t=0.02):
    """Blocky '42' built from boxes, lying in the XY plane, front face at +Z, total ~1.3h wide."""
    m = Mesh()
    u = h / 5.0
    w = u * 0.9  # stroke width
    # '4' : left stroke (upper half), cross bar, right stroke (full)
    m.add(box(0, 2.2 * u, -t, w, 5 * u, 0, color))
    m.add(box(0, 2.2 * u, -t, 3 * u, 2.2 * u + w, 0, color))
    m.add(box(3 * u - w, 0, -t, 3 * u, 5 * u, 0, color))
    ox = 4 * u
    # '2' : top bar, right upper stroke, middle bar, left lower stroke, bottom bar
    m.add(box(ox, 5 * u - w, -t, ox + 3 * u, 5 * u, 0, color))
    m.add(box(ox + 3 * u - w, 2.5 * u, -t, ox + 3 * u, 5 * u, 0, color))
    m.add(box(ox, 2.5 * u, -t, ox + 3 * u, 2.5 * u + w, 0, color))
    m.add(box(ox, 0, -t, ox + w, 2.5 * u + w, 0, color))
    m.add(box(ox, 0, -t, ox + 3 * u, w, 0, color))
    return m.transformed(T(x - 3.5 * u, y, z))


def build_concept_kit():
    # ======================================================== ARCHITECTURE
    m = Mesh()  # full-height glass panel (facade / sky walk)
    m.add(box(-1, 0, -0.03, 1, 3.0, 0.03, "glass"))
    for x0 in (-1.0, 0.95):
        m.add(box(x0, 0, -0.06, x0 + 0.05, 3.0, 0.06, "slate"))
    for y0 in (0, 1.0, 2.0, 2.95):
        m.add(box(-1, y0, -0.06, 1, y0 + 0.05, 0.06, "slate"))
    register(
        "wall_glass",
        "architecture",
        m,
        notes="Glass curtain wall, same footprint as wall. The pane is blended (OPACITY), the slate frame opaque.",
        envelope=dict(part="wall", open=1.0),
    )

    m = Mesh()  # glass balustrade 2 m
    for x0 in (-0.98, 0.94):
        m.add(box(x0, 0, -0.03, x0 + 0.04, 1.1, 0.03, "slate"))
    m.add(box(-1, 0.1, -0.012, 1, 1.0, 0.012, "glass"))
    m.add(box(-1, 1.05, -0.04, 1, 1.12, 0.04, "slate"))  # handrail
    register(
        "railing",
        "architecture",
        m,
        collider="box 2x1.1x0.1",
        notes="Sky-walk balustrade. Place along the track edges at x = ±3.2.",
    )

    m = Mesh()  # the big black 42 pillar from the board
    m.add(box(-0.4, 0, -0.4, 0.4, 3.0, 0.4, "charcoal"))
    m.add(digits_42("white", 0, 1.7, 0.42, h=0.7))  # front face (protrudes 2 cm: no z-fight)
    m.add(digits_42("white", 0, 1.7, 0.42, h=0.7), RY(180))  # back face
    m.add(box(-0.42, 0, -0.42, 0.42, 0.1, 0.42, "slate"))
    register(
        "pillar_42",
        "architecture",
        m,
        collider="box 0.8x3x0.8",
        notes="Signature black pillar with white 42 logo. Use at chunk entrances, never in a lane.",
    )

    m = box(-1, -0.1, -1, 1, 0, 1, "concrete", top="warm_gray")  # outdoor paving
    m.add(box(-1, -0.001, -1, 1, 0.001, -0.97, "concrete"))
    m.add(box(-1, -0.001, -1, -0.97, 0.001, 1, "concrete"))
    register(
        "floor_outdoor",
        "architecture",
        m,
        notes="2x2 m outdoor paving slab with grout lines (top at y=0).",
        envelope=dict(part="floor", open=0.0),
    )

    m = Mesh()  # tree (indoor atrium / outdoor)
    m.add(prism(6, 0.14, 1.3, "trunk", cy=0))
    m.add(box(-0.08, 1.2, -0.08, 0.08, 1.9, 0.08, "trunk"))
    m.add(box(-0.9, 1.3, -0.9, 0.9, 2.0, 0.9, "leaf", top="leaf_dark"))
    m.add(box(-0.65, 2.0, -0.65, 0.65, 2.5, 0.65, "leaf", top="leaf_dark"))
    m.add(box(-0.35, 2.5, -0.35, 0.35, 2.8, 0.35, "leaf_dark"))
    m.add(box(-0.6, 1.0, -0.6, 0.6, 1.35, 0.6, "leaf_dark"))
    register(
        "tree",
        "props",
        m,
        collider="cylinder r=0.2 (trunk)",
        notes="2.8 m tree. Scale 1.4x outdoors.",
    )

    m = Mesh()  # round planter bench (open space)
    m.add(prism(12, 1.1, 0.45, "concrete", top="wood_dark"))
    m.add(prism(12, 1.3, 0.08, "wood", cy=0.45))
    m.add(
        prism(12, 0.85, 0.1, "wood_dark", cy=0.45)
    )  # 2 cm taller than the seat ring: no coplanar caps
    register(
        "planter_bench",
        "props",
        m,
        collider="cylinder r=1.3 h=0.53",
        notes="Put a 'tree' at its centre (y=0.45). Outside the lanes (x = ±5).",
    )

    m = Mesh()  # outdoor bench
    for z0 in (-0.22, 0.0, 0.18):
        m.add(box(-0.8, 0.42, z0, 0.8, 0.47, z0 + 0.14, "wood"))
    for x0 in (-0.7, 0.62):
        m.add(box(x0, 0, -0.2, x0 + 0.08, 0.42, 0.3, "slate"))
    register("bench", "props", m, collider="box 1.6x0.47x0.56", notes="Outdoor slat bench.")

    m = Mesh()  # round ceiling light (open space)
    m.add(prism(16, 1.0, 0.08, "silver", cy=-0.08))
    m.add(prism(16, 0.92, 0.03, "white", cy=-0.11))
    m.add(box(-0.03, -0.08, -0.03, 0.03, 0, 0.03, "slate"))
    register(
        "ring_light",
        "architecture",
        m,
        notes="Pivot at ceiling contact; place at y=3.0 (emissive 'white').",
        light=dict(offset=(0, -0.1, 0), color=(0.98, 0.98, 0.98), radius=6),
    )

    m = Mesh()  # Thai lantern (hangs from ceiling); 0.72 m hang keeps it out of the runner camera
    m.add(box(-0.01, -0.15, -0.01, 0.01, 0, 0.01, "gold"))  # cord, 0 to -0.15
    m.add(prism(8, 0.12, 0.05, "gold", cy=-0.2))  # top cap, -0.15 to -0.2
    m.add(prism(8, 0.22, 0.32, "lantern", cy=-0.52))  # body, -0.2 to -0.52
    m.add(prism(8, 0.12, 0.05, "gold", cy=-0.57))  # bottom cap, -0.52 to -0.57
    m.add(box(-0.03, -0.72, -0.03, 0.03, -0.57, 0.03, "gold"))  # tassel, -0.57 to -0.72
    register(
        "lantern",
        "props",
        m,
        notes="Pivot at the ceiling hook; place at y=3.0 (Thai area). Hangs 0.72 m: the bottom clears the runner camera's line of sight.",
        instanced=True,
        light=dict(offset=(0, -0.36, 0), color=(0.7, 0.31, 0.11), radius=4),
    )

    m = Mesh()  # turnstile / speed gate: a hurdle (M3.9), 1.0 m top, 0.6 m deep
    for x0 in (-0.9, 0.55):
        m.add(box(x0, 0, -0.3, x0 + 0.35, 0.98, 0.3, "slate", top="silver"))
        m.add(box(x0 + 0.05, 0.98, -0.2, x0 + 0.3, 1.0, 0.2, "teal"))  # LED strip
    m.add(box(-0.55, 0.3, -0.02, -0.02, 0.9, 0.02, "glass"))  # flaps (closed)
    m.add(box(0.02, 0.3, -0.02, 0.55, 0.9, 0.02, "glass"))
    m.add(box(-0.55, 0.3, -0.025, 0.55, 0.34, 0.025, "silver"))
    register(
        "turnstile",
        "obstacles",
        m,
        collider="box 1.8x1x0.6",
        notes="Speed gate. Hurdle (1.0 m): jump over or change lane. Also scenery beside the lanes in gate_lobby.",
        context="any",
    )
    register(
        "speed_gate",
        "props",
        m,
        collider="box 1.8x1x0.6",
        notes="The turnstile mesh as scenery (M3.10): a chunk may not place an obstacle, so gate_lobby lines these beside the lanes.",
    )

    # ======================================================== OBSTACLES from the board
    m = Mesh()  # parcel: a hop (M3.9), 0.5 m top
    m.add(box(-0.35, 0, -0.3, 0.35, 0.495, 0.3, "cardboard"))
    m.add(box(-0.04, 0.495, -0.31, 0.04, 0.5, 0.31, "cardboard_dk"))  # tape
    m.add(box(-0.04, -0.001, 0.3, 0.04, 0.495, 0.305, "cardboard_dk"))
    register(
        "box",
        "obstacles",
        m,
        collider="box 0.7x0.5x0.6",
        notes="Hop (0.5 m): a parcel, jump.",
        context="any",
    )

    m = Mesh()  # box stack: a dodge (M3.9), 1.8 m top
    m.add(box(-0.45, 0, -0.45, 0.45, 0.8, 0.45, "cardboard"))
    m.add(box(-0.06, 0.8, -0.46, 0.06, 0.805, 0.46, "cardboard_dk"))
    m.add(box(-0.2, 0.8, -0.35, 0.5, 1.4, 0.35, "cardboard"))
    m.add(box(0.1, 1.4, -0.36, 0.2, 1.405, 0.36, "cardboard_dk"))
    m.add(box(-0.5, 0.8, -0.1, -0.2, 1.1, 0.4, "cardboard"))
    m.add(box(-0.1, 1.4, -0.3, 0.4, 1.795, 0.25, "cardboard_dk"))
    m.add(box(0.1, 1.795, -0.31, 0.2, 1.8, 0.26, "cardboard"))  # tape
    register(
        "box_stack",
        "obstacles",
        m,
        collider="box 1x1.8x0.9",
        notes="Dodge (1.8 m): forces a lane change.",
        context="indoor",
    )

    m = Mesh()  # fallen monitor (low, jump)
    imac = KIT["imac"]["mesh"]
    m.add(imac, T(0.1, 0.0, -0.15) @ RY(-30) @ RX(-50))  # knocked over, leaning back
    m.add(box(-0.55, 0, -0.35, -0.1, 0.03, -0.2, "silver"))  # keyboard
    m.add(box(0.3, 0, 0.2, 0.42, 0.03, 0.3, "silver"))  # mouse
    register(
        "fallen_monitor",
        "obstacles",
        m,
        collider="box 1x0.3x0.8",
        notes="Scenery since M3.9: at 0.3 m it reads as neither a hop nor a hurdle. Keep it off the lanes.",
    )

    # ======================================================== COLLECTIBLES (bonus ideas on the board)
    m = Mesh()  # Thai iced tea
    m.add(prism(8, 0.11, 0.22, "tea", cy=-0.15, rot=math.pi / 8))
    m.add(prism(8, 0.115, 0.08, "tea_cream", cy=0.07, rot=math.pi / 8))
    m.add(prism(8, 0.12, 0.02, "white", cy=0.15, rot=math.pi / 8))  # lid
    m.add(box(-0.012, 0.15, -0.012, 0.012, 0.32, 0.012, "white"), RZ(-12))  # straw
    register(
        "thai_tea",
        "collectibles",
        m,
        collider="sphere r=0.3",
        notes="Pivot = centre; hover + spin like the coin.",
    )

    m = Mesh()  # Thai flower (stylised marigold/lotus)
    for i in range(6):
        petal = box(-0.07, 0, -0.03, 0.26, 0.05, 0.03, "flower", top="flower")
        m.add(petal, RY(i * 60) @ RZ(28))
    for i in range(6):
        petal = box(-0.05, 0, -0.025, 0.18, 0.045, 0.025, "flower")
        m.add(petal, T(0, 0.06, 0) @ RY(i * 60 + 30) @ RZ(50))
    m.add(prism(6, 0.07, 0.07, "flower_core", cy=0.05))
    m.add(box(-0.015, -0.3, -0.015, 0.015, 0, 0.015, "leaf_dark"))  # stem
    register(
        "thai_flower",
        "collectibles",
        m,
        collider="sphere r=0.3",
        notes="Pivot = centre of the bloom.",
    )

    m = Mesh()  # royal emblem (stylised gold spire ornament)
    m.add(prism(8, 0.26, 0.04, "gold", cy=-0.3))
    m.add(prism(8, 0.16, 0.08, "gold", cy=-0.26))
    spire = Mesh()
    spire.add(wedge(-0.12, 0, -0.12, 0.12, 0.5, 0.0, "gold"))
    spire.add(wedge(-0.12, 0, -0.12, 0.12, 0.5, 0.0, "gold"), RY(180))
    spire.add(wedge(-0.12, 0, -0.12, 0.12, 0.5, 0.0, "gold"), RY(90))
    spire.add(wedge(-0.12, 0, -0.12, 0.12, 0.5, 0.0, "gold"), RY(270))
    m.add(spire, T(0, -0.18, 0))
    m.add(box(-0.02, 0.3, -0.02, 0.02, 0.42, 0.02, "gold"))
    for sgn in (-1, 1):  # side flames
        m.add(box(0, 0, -0.03, 0.18, 0.05, 0.03, "gold"), T(sgn * 0.14, -0.1, 0) @ RZ(sgn * 55))
    register(
        "royal_emblem",
        "collectibles",
        m,
        collider="sphere r=0.35",
        notes="Rare collectible; pivot = centre.",
    )

    # ======================================================== PLAYER v2 (hoodie, ponytail, headphones, sneakers)
    for k in ("char_head", "char_torso", "char_arm", "char_leg"):
        KIT.pop(k, None)

    m = Mesh()  # head, pivot = neck
    m.add(box(-0.18, 0, -0.17, 0.18, 0.34, 0.17, "skin"))
    m.add(box(-0.19, 0.2, -0.18, 0.19, 0.36, 0.18, "hair"))  # cap
    m.add(box(-0.19, 0.27, 0.17, 0.19, 0.36, 0.2, "hair"))  # bangs
    m.add(box(-0.19, 0.08, -0.2, 0.19, 0.28, -0.17, "hair"))  # back of head
    m.add(box(-0.08, 0.3, -0.3, 0.08, 0.42, -0.14, "hair"))  # bun / ponytail
    m.add(box(-0.1, 0.17, 0.17, -0.05, 0.22, 0.18, "hair"))  # eyes
    m.add(box(0.05, 0.17, 0.17, 0.1, 0.22, 0.18, "hair"))
    register(
        "char_head",
        "character",
        m,
        instanced=False,
        notes="Pivot = neck (bottom). Bun at the back.",
    )

    m = Mesh()  # torso = hoodie, pivot = hip centre
    m.add(box(-0.25, 0, -0.15, 0.25, 0.58, 0.15, "shirt"))
    m.add(box(-0.22, 0.46, -0.24, 0.22, 0.6, -0.14, "shirt"))  # hood resting on the back
    m.add(box(-0.1, 0.58, -0.08, 0.1, 0.64, 0.08, "skin"))  # neck
    m.add(box(-0.14, 0.53, -0.16, 0.14, 0.6, 0.17, "silver"))  # headphones band around the neck
    m.add(box(-0.19, 0.5, 0.08, -0.13, 0.6, 0.18, "silver"))  # ear cups
    m.add(box(0.13, 0.5, 0.08, 0.19, 0.6, 0.18, "silver"))
    m.add(digits_42("white", 0, 0.24, 0.17, h=0.22))  # chest logo (2 cm proud of the hoodie)
    m.add(box(-0.25, 0.0, -0.155, 0.25, 0.05, 0.155, "pants"))  # waistband
    register(
        "char_torso",
        "character",
        m,
        instanced=False,
        attach=dict(
            neck=[0, 0.64, 0],
            shoulder_l=[-0.31, 0.52, 0],
            shoulder_r=[0.31, 0.52, 0],
            hip_l=[-0.13, 0, 0],
            hip_r=[0.13, 0, 0],
        ),
        notes="Root part. Place at y=0.80 (leg length) for the standing pose.",
    )

    m = Mesh()  # arm, pivot = shoulder
    m.add(box(-0.08, -0.5, -0.085, 0.08, 0, 0.085, "shirt"))
    m.add(box(-0.085, -0.56, -0.09, 0.085, -0.5, 0.09, "white"))  # white cuff
    m.add(box(-0.065, -0.64, -0.07, 0.065, -0.56, 0.07, "skin"))  # hand
    register("char_arm", "character", m, instanced=False, notes="Pivot = shoulder; hangs down -Y.")

    m = Mesh()  # leg, pivot = hip; cargo pants + chunky sneaker
    m.add(box(-0.11, -0.72, -0.11, 0.11, 0, 0.11, "pants"))
    m.add(box(-0.115, -0.46, 0.1, 0.115, -0.3, 0.115, "knee_gray"))  # knee patch
    m.add(box(-0.13, -0.3, -0.115, -0.11, -0.12, 0.08, "knee_gray"))  # cargo pocket
    m.add(box(-0.11, -0.8, -0.11, 0.11, -0.7, 0.19, "shoes"))  # sneaker
    m.add(box(-0.115, -0.8, -0.115, 0.115, -0.76, 0.195, "warm_gray"))  # sole
    register(
        "char_leg",
        "character",
        m,
        instanced=False,
        notes="Pivot = hip. Leg length 0.80 m => torso root at y=0.80.",
    )

    # ======================================================== COMPANION CAT (board: black kitten, teal collar)
    m = Mesh()  # body + legs, pivot = ground under chest
    m.add(box(-0.1, 0.16, -0.26, 0.1, 0.34, 0.2, "cat"))
    for x0 in (-0.085, 0.035):
        for z0 in (-0.22, 0.1):
            m.add(box(x0, 0, z0, x0 + 0.05, 0.17, z0 + 0.06, "cat"))
    m.add(
        box(-0.11, 0.26, 0.13, 0.11, 0.3, 0.21, "teal")
    )  # collar (proud of the body on all sides)
    register(
        "cat_body",
        "character",
        m,
        instanced=False,
        attach=dict(neck=[0, 0.32, 0.2], tail=[0, 0.3, -0.26]),
        notes="Companion root. Runs beside the player, 0.65 m to the left (x -0.65), 0.3 m behind.",
    )

    m = Mesh()  # head, pivot = neck (back-bottom of head)
    m.add(box(-0.1, -0.04, 0, 0.1, 0.16, 0.2, "cat"))
    for sgn in (-1, 1):  # ears
        m.add(
            box(-0.03, 0, -0.03, 0.03, 0.1, 0.03, "cat"), T(sgn * 0.065, 0.14, 0.06) @ RZ(-sgn * 12)
        )
    m.add(box(-0.075, 0.05, 0.2, -0.03, 0.085, 0.205, "cat_eye"))  # eyes
    m.add(box(0.03, 0.05, 0.2, 0.075, 0.085, 0.205, "cat_eye"))
    register(
        "cat_head",
        "character",
        m,
        instanced=False,
        notes="Pivot = neck; attach at cat_body.attach.neck.",
    )

    m = Mesh()  # tail, pivot = base, points up/back
    m.add(box(-0.025, 0, -0.025, 0.025, 0.3, 0.025, "cat"), RX(-35))
    register(
        "cat_tail", "character", m, instanced=False, notes="Pivot = base; wag with Rz(sin(t))."
    )
