#!/usr/bin/env python3
"""
Chunk prefabs — the "TRACK CHUNK EXAMPLES (MODULAR)" row of the concept board, as data.

Each chunk is 12 m long (z from 0 to -12), lanes at x = -2/0/+2, and is a flat list of
placements: (asset, x, y, z, rotY_deg, scale).  Exported to out/chunks.json so the game can
load the same layouts your generator picks from.  Obstacle rows always leave >= 1 lane free.
"""

import json
import os

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "assets")
L = 12  # chunk length


def P(asset, x, y, z, ry: float = 0, s=1.0):
    return dict(asset=asset, pos=[round(x, 3), round(y, 3), round(z, 3)], rot_y=ry, scale=s)


def floor(
    tile_a="floor_tile_a",
    tile_b="floor_tile_b",
    half_w=6,
    y: float = 0,
    z0: float = 0,
    length=L,
):
    out = []
    for zi in range(length // 2):
        for xi in range(-half_w // 2, half_w // 2):
            z = z0 - zi * 2 - 1
            x = xi * 2 + 1
            out.append(P(tile_a if (xi + zi) % 2 == 0 else tile_b, x, y, z))
    return out


def ceiling(half_w=6, y=3.0, lights=True):
    out = []
    for zi in range(L // 2):
        z = -zi * 2 - 1
        for xi in range(-half_w // 2, half_w // 2):
            out.append(P("ceiling_tile", xi * 2 + 1, y, z))
        if lights and zi % 2 == 0:
            for x in (-3, 0, 3):
                if abs(x) < half_w:
                    out.append(P("ceiling_light", x, y, z))
    return out


def side_walls(half_w=6, pattern=("wall", "wall_window", "wall"), left=None, right=None):
    out = []
    for zi in range(L // 2):
        z = -zi * 2 - 1
        lw = (left or pattern)[zi % len(left or pattern)]
        rw = (right or pattern)[zi % len(right or pattern)]
        out.append(P(lw, -half_w, 0, z, -90))
        out.append(P(rw, half_w, 0, z, 90))
    return out


def lab_rows(zs, side_x=4.3, chair_x=3.5):
    out = []
    for z in zs:
        for side in (-1, 1):
            out += [
                P("desk", side * side_x, 0, z, -90 * side),
                P("imac", side * side_x, 0.75, z, -90 * side),
                P("chair", side * chair_x, 0, z, -90 * side),
            ]
    return out


def coins(lane, zs, asset="coin", y=1.0):
    return [P(asset, lane, y, z, (i * 30) % 360) for i, z in enumerate(zs)]


CHUNKS = {}

# 1. STRAIGHT — plain corridor section, cheap, used as filler between feature chunks
CHUNKS["straight"] = dict(
    tags=["filler"],
    ceiling_y=3.0,
    placements=floor()
    + ceiling()
    + side_walls()
    + [
        P("pillar", -5.6, 0, -2),
        P("pillar", 5.6, 0, -2),
        P("pillar", -5.6, 0, -8),
        P("pillar", 5.6, 0, -8),
    ]
    + [P("ceiling_beam", x, 2.8, z) for z in (-2, -8) for x in range(-5, 6, 2)]
    + [P("locker", -5.7, 0, z) for z in (-4, -4.5, -5, -5.5, -6)]
    + [P("plant", 5.3, 0, -4), P("sign", 5.2, 0, -9.5, -30)]
    + [P("box", -2, 0, -5), P("barrier", 2, 0, -9)]
    + coins(0, (-4, -5, -6)),
)

# 2. DESK AREA — computer lab (the hero chunk, see the board's '2. COMPUTER LAB')
CHUNKS["desk_area"] = dict(
    tags=["lab"],
    ceiling_y=3.0,
    placements=floor()
    + ceiling()
    + side_walls(pattern=("wall", "wall_window", "wall_window"))
    + [P("pillar_42", -5.4, 0, -1), P("pillar_42", 5.4, 0, -1)]
    + lab_rows((-3, -5, -7, -9, -11))
    + [P("crate", -2, 0, -4), P("chair_stack", 0, 0, -7), P("fallen_monitor", 2, 0, -10)]
    + coins(2, (-3, -4, -5))
    + coins(-2, (-8, -9, -10)),
)

# 3. NARROW CORRIDOR — walls pulled in to x = ±4, black 42 pillars, boxes
CHUNKS["narrow_corridor"] = dict(
    tags=["corridor"],
    ceiling_y=3.0,
    placements=floor(half_w=4)
    + ceiling(half_w=4)
    + side_walls(half_w=4, pattern=("wall", "wall", "door", "wall", "wall_window", "wall"))
    + [
        P("pillar_42", -3.6, 0, -0.6),
        P("pillar_42", 3.6, 0, -0.6),
        P("pillar_42", -3.6, 0, -11.4),
        P("pillar_42", 3.6, 0, -11.4),
    ]
    + [P("sign", 3.4, 0, -6, -45), P("plant", -3.5, 0, -9)]
    + [
        P("box_stack", 0, 0, -3.5),
        P("box", 2, 0, -3.5),
        P("low_bar", -1, 0, -8),
        P("box", -2, 0, -11),
    ]
    + coins(-2, (-2.5, -3.5, -4.5))
    + coins(2, (-7, -8, -9), asset="thai_tea"),
)

# 4. STAIRS — rises 1 m across all three lanes at z = -4..-6, upper landing continues at y = 1
CHUNKS["stairs"] = dict(
    tags=["elevation"],
    ceiling_y=4.0,
    exit_y=1.0,
    placements=floor(length=4)
    + floor(y=1.0, z0=-6, length=6)
    + [P("stairs", x, 0, -4) for x in (-5, -3, -1, 1, 3, 5)]
    + [P("stairs", x, 0.5, -5) for x in ()]  # (single flight; see notes)
    + [P("wall", -6, 0, z, -90) for z in (-1, -3)]
    + [P("wall", 6, 0, z, 90) for z in (-1, -3)]
    + [P("wall", -6, 1.0, z, -90) for z in (-5, -7, -9, -11)]
    + [P("wall", 6, 1.0, z, 90) for z in (-5, -7, -9, -11)]
    + [P("railing", -3.2, 1.0, z, 0) for z in (-7, -9, -11)]
    + [P("railing", 3.2, 1.0, z, 180) for z in (-7, -9, -11)]
    + [P("pillar_42", -5.4, 0, -2), P("pillar_42", 5.4, 0, -2)]
    + [P("plant", -4.5, 1.0, -8), P("plant", 4.5, 1.0, -8)]
    + [P("ceiling_tile", x, 4.0, z) for z in range(-1, -12, -2) for x in range(-5, 6, 2)]
    + [P("ceiling_light", x, 4.0, z) for z in (-3, -9) for x in (-3, 0, 3)]
    + [P("barrier", 0, 1.0, -9)]
    + coins(2, (-7, -8, -9), y=2.0),
)

# 5. OPEN SPACE — common area: tree in a planter bench on each side, round lights, glass walls
CHUNKS["open_space"] = dict(
    tags=["atrium"],
    ceiling_y=3.0,
    placements=floor()
    + ceiling(lights=False)
    + side_walls(pattern=("wall_glass",))
    + [P("ring_light", 0, 3.0, -3), P("ring_light", 0, 3.0, -9)]
    + [
        P("planter_bench", -5, 0, -6),
        P("tree", -5, 0.45, -6),
        P("planter_bench", 5, 0, -6),
        P("tree", 5, 0.45, -6),
    ]
    + [P("bench", -4.5, 0, -1.5, 90), P("bench", 4.5, 0, -10.5, -90)]
    + [P("plant", -5.5, 0, -11), P("plant", 5.5, 0, -1)]
    + [P("turnstile", -2, 0, -4), P("turnstile", 2, 0, -4), P("box_stack", 0, 0, -9)]
    + coins(0, (-3, -4, -5))
    + coins(-2, (-8, -9, -10), asset="thai_flower"),
)

# 6. SKY WALK — the glass bridge: no walls, railings at x = ±3.2, sky all around
CHUNKS["sky_walk"] = dict(
    tags=["bridge", "outdoor"],
    ceiling_y=None,
    placements=floor(half_w=4, tile_a="floor_outdoor", tile_b="floor_outdoor")
    + [P("railing", -3.2, 0, z, 0) for z in range(-1, -12, -2)]
    + [P("railing", 3.2, 0, z, 180) for z in range(-1, -12, -2)]
    + [P("pillar", -3.6, 0, z) for z in (-0.3, -11.7)]
    + [P("pillar", 3.6, 0, z) for z in (-0.3, -11.7)]
    + [P("ceiling_beam", x, 2.8, z) for z in (-0.3, -11.7) for x in range(-3, 4, 2)]
    + [P("low_bar", 1, 0, -4), P("box", -2, 0, -8), P("barrier", 2, 0, -10)]
    + coins(-2, (-3, -4, -5))
    + coins(0, (-7, -8, -9), asset="royal_emblem", y=1.2),
)

# 7. THAI AREA — spirit house shrine, lanterns, gable over the door, flowers
CHUNKS["thai_area"] = dict(
    tags=["thai", "feature"],
    ceiling_y=3.0,
    placements=floor()
    + ceiling(lights=False)
    + side_walls(
        left=("wall", "wall", "door", "wall", "wall_window", "wall"),
        right=("wall_window", "wall", "wall", "wall", "door", "wall"),
    )
    + [P("thai_gable", -6, 3.0, -5, -90), P("thai_gable", 6, 3.0, -9, 90)]
    + [
        P("spirit_house", 5.0, 0, -6, -20),
        P("plant", 5.4, 0, -7),
        P("plant", 4.4, 0, -5.2),
        P("plant", -5.3, 0, -3),
        P("plant", -5.3, 0, -9),
    ]
    + [P("lantern", x, 3.0, z) for z in (-2, -6, -10) for x in (-3, 0, 3)]
    + [
        P("pillar", -5.6, 0, -1),
        P("pillar", 5.6, 0, -1),
        P("pillar", -5.6, 0, -11),
        P("pillar", 5.6, 0, -11),
    ]
    + [P("bench", -4.5, 0, -6, 90)]
    + [P("barrier", -2, 0, -4), P("crate", 2, 0, -8), P("chair_stack", 0, 0, -11)]
    + coins(0, (-3, -4, -5), asset="thai_flower")
    + coins(2, (-3, -4, -5))
    + coins(-2, (-9, -10, -11), asset="thai_tea"),
)

# 8. ENTRANCE — outdoor approach: paving, glass facade, big 42 pillars, trees, a row of turnstiles
CHUNKS["entrance"] = dict(
    tags=["outdoor", "start"],
    ceiling_y=None,
    placements=floor(half_w=8, tile_a="floor_outdoor", tile_b="floor_outdoor")
    + [
        P("wall_glass", x, 0, -12, 0) for x in range(-7, 8, 2) if abs(x) > 2
    ]  # facade at the far end
    + [P("door", -1, 0, -12, 0), P("door", 1, 0, -12, 0)]
    + [P("pillar_42", -3.2, 0, -11.2), P("pillar_42", 3.2, 0, -11.2)]
    + [P("wall_glass", -8, 0, z, -90) for z in range(-7, -12, -2)]
    + [P("wall_glass", 8, 0, z, 90) for z in range(-7, -12, -2)]
    + [
        P("tree", -6.5, 0, -2, 0, 1.4),
        P("tree", 6.5, 0, -3, 40, 1.4),
        P("tree", -6.8, 0, -6, 80, 1.2),
    ]
    + [
        P("bench", -4.5, 0, -4, 90),
        P("bench", 4.5, 0, -6, -90),
        P("plant", 4.2, 0, -9.5),
        P("plant", -4.2, 0, -9.5),
    ]
    + [P("turnstile", -2, 0, -8), P("turnstile", 2, 0, -8)]  # middle lane open
    + coins(0, (-7, -8, -9))
    + coins(2, (-2, -3, -4)),
)


def export():
    os.makedirs(OUT, exist_ok=True)
    data = dict(chunk_length=L, lanes=[-2, 0, 2], chunks=CHUNKS)
    with open(os.path.join(OUT, "chunks.json"), "w") as f:
        json.dump(data, f, indent=1)
    with open(os.path.join(OUT, "kit.json")) as f:
        kit = json.load(f)["assets"]
    for name, c in CHUNKS.items():
        tris = sum(kit[p["asset"]]["tris"] for p in c["placements"])
        missing = {p["asset"] for p in c["placements"] if p["asset"] not in kit}
        print(
            f"{name:16s} {len(c['placements']):4d} instances {tris:6d} tris  {'MISSING ' + str(missing) if missing else ''}"
        )
    return data


if __name__ == "__main__":
    export()
