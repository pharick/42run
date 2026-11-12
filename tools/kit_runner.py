"""
The runner v3: a nine-part, fifteen-instance character from the concept sheet (docs/42run_concept.png).
Imported by kitgen.build_kit() after the campus kit.

The v2 runner (`char_torso`, `char_head`, `char_arm`, `char_leg`) stays in the kit untouched, so the
game keeps drawing it until the rig moves to these parts (PLAN.md, M4.15). Every part is modelled
facing +Z with its pivot at the joint it turns about; each end that meets another part is a low-poly
dome centred on the shared pivot, so a bent elbow or knee stays closed at any angle.

Hierarchy (sockets are `attach` points on the parent, model space, m):

    runner_pelvis              root, pivot = hip centre, 0.80 m above the feet
      waist  -> runner_chest   pivot = waist; hoodie, hood, headphones, bag
        neck       -> runner_head
        shoulder_l -> runner_upper_arm -> elbow -> runner_forearm -> wrist -> runner_hand
        shoulder_r -> (the same three parts)
      hip_l  -> runner_thigh -> knee -> runner_shin -> ankle -> runner_foot
      hip_r  -> (the same three parts)
"""

import math
from collections.abc import Callable, Sequence

import numpy as np

from kit_concept import logo_42
from kitgen import RY, Mesh, box, register

# A loft section: position along the loft axis, half sizes (a across u, b across v), corner
# radius, centre offset (du, dv). For a Y loft u = x and v = z; for a Z loft u = x and v = y; for
# an X loft u = z and v = y.
Section = tuple[float, float, float, float, float, float]
# Picks a face's swatch from its band (-1 the first cap, len(sections) - 1 the last) and the angle
# of its outward direction in the (u, v) plane, in degrees [0, 360); None on a cap.
ColorFn = Callable[[int, float | None], str]

RING_SEGMENTS = 2  # corner segments of a rounded rectangle: 12 points a ring
ROUND = 0.65  # corner radius over half size of a circle(): flats a third of the width


def sec(h: float, a: float, b: float, r: float, du: float = 0.0, dv: float = 0.0) -> Section:
    return (h, a, b, r, du, dv)


def circle(h: float, radius: float, du: float = 0.0, dv: float = 0.0) -> Section:
    """A round section: a rounded square whose short flats face +-u and +-v (12 faces)."""
    return (h, radius, radius, ROUND * radius, du, dv)


def rrect(a: float, b: float, r: float) -> list[tuple[float, float]]:
    """A rounded rectangle's ring, counter-clockwise in (u, v); always 4 * (RING_SEGMENTS + 1)
    points, so rings of any shape loft together. Coincident points make degenerate faces, which
    Mesh.write_obj drops."""
    r = min(r, a, b)
    pts = []
    for k, (su, sv) in enumerate(((1, 1), (-1, 1), (-1, -1), (1, -1))):
        cu, cv = su * (a - r), sv * (b - r)
        for i in range(RING_SEGMENTS + 1):
            t = math.pi / 2 * (k + i / RING_SEGMENTS)
            pts.append((cu + r * math.cos(t), cv + r * math.sin(t)))
    return pts


def _to3d(axis: str, h: float, u: float, v: float) -> tuple[float, float, float]:
    if axis == "y":
        return (u, h, v)
    if axis == "z":
        return (u, v, h)
    return (h, v, u)  # x


def _oriented(tri: np.ndarray, outward: np.ndarray) -> list:
    n = np.cross(tri[1] - tri[0], tri[2] - tri[0])
    return list(tri) if float(np.dot(n, outward)) >= 0 else list(tri[::-1])


def loft(sections: Sequence[Section], color: str | ColorFn, axis: str = "y") -> Mesh:
    """A closed solid through rounded-rectangle rings, capped at both ends. Side faces are
    triangles (rings of different proportions are not planar quads); each one faces away from the
    loft's centre line, caps face along the axis."""
    pick: ColorFn = (lambda _band, _angle: color) if isinstance(color, str) else color
    rings = []
    for h, a, b, r, du, dv in sections:
        rings.append(
            (
                np.array([_to3d(axis, h, du + u, dv + v) for u, v in rrect(a, b, r)]),
                np.array(_to3d(axis, h, du, dv)),
            )
        )
    m = Mesh()
    count = len(rings[0][0])
    for band in range(len(rings) - 1):
        (ra, ca), (rb, cb) = rings[band], rings[band + 1]
        for i in range(count):
            j = (i + 1) % count
            mid = (ra[i] + ra[j] + rb[i] + rb[j]) / 4
            centre = (ca + cb) / 2
            outward = mid - centre
            mu, mv = _uv(axis, outward)
            angle = math.degrees(math.atan2(mv, mu)) % 360
            col = pick(band, angle)
            for tri in (np.array([ra[i], ra[j], rb[j]]), np.array([ra[i], rb[j], rb[i]])):
                m.poly(_oriented(tri, outward), col)
    for band, (ring, centre), other in (
        (-1, rings[0], rings[1]),
        (len(rings) - 1, rings[-1], rings[-2]),
    ):
        outward = centre - other[1]
        pts = ring
        n = np.cross(pts[1] - pts[0], pts[2] - pts[0])
        if np.linalg.norm(n) < 1e-12:  # a coincident first pair: take the ring's area instead
            n = sum(np.cross(pts[k], pts[(k + 1) % count]) for k in range(count))
        m.poly(list(pts) if float(np.dot(n, outward)) >= 0 else list(pts[::-1]), pick(band, None))
    return m


def _uv(axis: str, p: np.ndarray) -> tuple[float, float]:
    if axis == "y":
        return float(p[0]), float(p[2])
    if axis == "z":
        return float(p[0]), float(p[1])
    return float(p[2]), float(p[1])


def dome(h: float, a: float, b: float, r: float, direction: float, du=0.0, dv=0.0) -> list[Section]:
    """Sections of a low-poly half ellipsoid from its equator at `h` toward `direction` (+1 or -1),
    the pole radius (a + b) / 2: the equator first. A loft that ends in one closes over its pivot."""
    pole = (a + b) / 2
    out = []
    for deg in (0, 40, 70):
        c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
        out.append(sec(h + direction * pole * s, a * c, b * c, r * c, du, dv))
    return out


def limb(length: float, top: float, body: Sequence[Section], bottom: float) -> list[Section]:
    """A limb segment hanging down -Y from a pivot at 0: a dome of radius `top` around the pivot,
    the `body` sections, a dome of radius `bottom` around the child's pivot at -`length`."""
    return [
        *reversed(dome(0.0, top, top, ROUND * top, +1)),
        *body,
        *dome(-length, bottom, bottom, ROUND * bottom, -1),
    ]


def bar(p0, p1, normal, width: float, thick: float, color: str) -> Mesh:
    """A flat strap from `p0` to `p1`, `width` m across, `thick` m along `normal` from the line."""
    p0, p1, nrm = np.array(p0, float), np.array(p1, float), np.array(normal, float)
    d = p1 - p0
    side = np.cross(d, nrm)
    side = side / np.linalg.norm(side) * width / 2
    nrm = nrm / np.linalg.norm(nrm) * thick
    c = [p0 - side, p0 + side, p1 + side, p1 - side]
    corners = [*c, *(p + nrm for p in c)]
    centre = sum(corners) / 8
    m = Mesh()
    for face in (
        (0, 1, 2, 3),
        (7, 6, 5, 4),
        (0, 4, 5, 1),
        (1, 5, 6, 2),
        (2, 6, 7, 3),
        (3, 7, 4, 0),
    ):
        pts = np.array([corners[k] for k in face])
        n = np.cross(pts[1] - pts[0], pts[2] - pts[0])
        outward = pts.mean(0) - centre
        m.poly(list(pts) if float(np.dot(n, outward)) >= 0 else list(pts[::-1]), color)
    return m


def spike(base, tip, radius: float, color: str) -> Mesh:
    """A four-sided pyramid from a square base of half size `radius` around `base` to `tip`: a
    tuft of hair."""
    base, tip = np.array(base, float), np.array(tip, float)
    d = tip - base
    d /= np.linalg.norm(d)
    helper = np.array([0.0, 0.0, 1.0]) if abs(d[2]) < 0.9 else np.array([1.0, 0.0, 0.0])
    e1 = np.cross(d, helper)
    e1 /= np.linalg.norm(e1)
    e2 = np.cross(d, e1)
    quad = [base + radius * (e1 * su + e2 * sv) for su, sv in ((1, 1), (-1, 1), (-1, -1), (1, -1))]
    centre = (sum(quad) / 4 + tip) / 2
    m = Mesh()
    faces = [[quad[0], quad[1], quad[2], quad[3]]]
    faces += [[quad[k], quad[(k + 1) % 4], tip] for k in range(4)]
    for f in faces:
        pts = np.array(f)
        n = np.cross(pts[1] - pts[0], pts[2] - pts[0])
        outward = pts.mean(0) - centre
        m.poly(list(pts) if float(np.dot(n, outward)) >= 0 else list(pts[::-1]), color)
    return m


def between(angle: float | None, lo: float, hi: float) -> bool:
    """Whether `angle` (degrees) lies in [lo, hi], the range allowed to wrap past 360."""
    if angle is None:
        return False
    lo, hi = lo % 360, hi % 360
    return lo <= angle <= hi if lo <= hi else angle >= lo or angle <= hi


# --------------------------------------------------------------------------- dimensions (m)
HIP_HEIGHT = 0.80  # pelvis pivot above the feet: thigh + shin + ankle height
HIP_X = 0.10  # hip joints either side of the pelvis pivot
WAIST_Y = 0.12  # chest pivot above the hips
NECK_Y = 0.52  # head pivot above the waist (0.64 above the hips, as v2)
SHOULDER = (0.25, 0.37)  # x, y of the shoulder joints above the waist
UPPER_ARM = 0.27  # shoulder to elbow
FOREARM = 0.23  # elbow to wrist
THIGH = 0.375  # hip to knee
SHIN = 0.34  # knee to ankle
ANKLE_Y = HIP_HEIGHT - THIGH - SHIN  # ankle above the sole, 0.085


def build_runner_kit():
    notes = "Runner v3 (concept sheet). Faces +Z; pivot = "

    # ---------------------------------------------------------------- pelvis: the joggers' seat
    m = loft(
        [
            sec(-0.16, 0.13, 0.10, 0.08),
            sec(-0.06, 0.20, 0.13, 0.09),
            sec(0.06, 0.20, 0.13, 0.09),
            sec(WAIST_Y, 0.19, 0.125, 0.08),
        ],
        lambda band, _a: "charcoal" if band == 2 else "shirt",  # waistband under the hem
    )
    register(
        "runner_pelvis",
        "character",
        m,
        instanced=False,
        attach=dict(
            waist=[0, WAIST_Y, 0],
            hip_l=[-HIP_X, 0, 0],
            hip_r=[HIP_X, 0, 0],
        ),
        notes=notes + f"hip centre, {HIP_HEIGHT} m above the feet. Root of the runner v3 rig.",
    )

    # ---------------------------------------------------------------- chest: oversized hoodie
    def hoodie(band: int, _angle: float | None) -> str:
        return "black" if band == 0 else "shirt"  # ribbed hem

    m = loft(
        [
            sec(-0.10, 0.22, 0.145, 0.07),
            sec(-0.05, 0.22, 0.145, 0.07),
            sec(0.20, 0.235, 0.15, 0.08),
            sec(0.33, 0.245, 0.145, 0.08),
            sec(0.40, 0.20, 0.13, 0.07),
            sec(0.43, 0.12, 0.10, 0.05),
        ],
        hoodie,
    )
    # the hood bunched around the neck, and its lump on the upper back
    m.add(
        loft(
            [
                sec(0.38, 0.165, 0.135, 0.1, dv=-0.02),
                sec(0.45, 0.155, 0.13, 0.1, dv=-0.02),
                sec(0.47, 0.125, 0.1, 0.08, dv=-0.02),
            ],
            "shirt",
        )
    )
    m.add(
        loft(
            [
                sec(0.36, 0.10, 0.04, 0.035, dv=-0.15),
                sec(0.42, 0.13, 0.06, 0.05, dv=-0.15),
                sec(0.47, 0.11, 0.05, 0.04, dv=-0.13),
            ],
            "shirt",
        )
    )
    m.add(loft([circle(0.40, 0.055), circle(NECK_Y + 0.01, 0.05)], "skin"))  # neck
    # headphones resting on the collar: teal cups either side, a charcoal band behind the neck
    for sgn in (-1, 1):
        m.add(
            loft(
                [
                    circle(sgn * 0.075, 0.045, du=0.05, dv=0.475),
                    circle(sgn * 0.115, 0.042, du=0.05, dv=0.475),
                ],
                "teal",
                axis="x",
            )
        )
        m.add(
            bar(
                (sgn * 0.1, 0.48, 0.03),
                (sgn * 0.085, 0.49, -0.08),
                (sgn, 0.0, 0.0),
                0.025,
                0.012,
                "charcoal",
            )
        )
    m.add(bar((-0.09, 0.49, -0.095), (0.09, 0.49, -0.095), (0, 0, -1), 0.025, 0.012, "charcoal"))
    # the 42s: small on the chest, big on the back (what the gameplay camera sees)
    m.add(logo_42("white", 0, 0.27, 0.152, h=0.09, t=0.01))
    m.add(logo_42("white", 0, 0.06, 0.157, h=0.14, t=0.01), RY(180))
    # crossbody bag: a teal pouch on the belly, its strap up to the right shoulder, over it, and
    # high across the back to the left armpit, clear of both logos
    m.add(
        loft(
            [
                sec(0.0, 0.07, 0.03, 0.02, du=-0.12, dv=0.172),
                sec(0.12, 0.07, 0.03, 0.02, du=-0.12, dv=0.168),
            ],
            lambda band, _a: "slate" if band == -1 else "teal",
        )
    )
    m.add(box(-0.17, 0.085, 0.199, -0.07, 0.12, 0.203, "slate"))  # flap edge
    m.add(bar((-0.05, 0.11, 0.15), (0.19, 0.40, 0.13), (0, 0, 1), 0.03, 0.008, "charcoal"))
    m.add(bar((0.19, 0.40, 0.13), (0.17, 0.425, 0.0), (0, 1, 0.2), 0.03, 0.008, "charcoal"))
    m.add(bar((0.17, 0.425, 0.0), (0.18, 0.40, -0.13), (0, 1, -0.2), 0.03, 0.008, "charcoal"))
    m.add(bar((0.18, 0.40, -0.135), (-0.235, 0.26, -0.15), (0, 0, -1), 0.03, 0.008, "charcoal"))
    register(
        "runner_chest",
        "character",
        m,
        instanced=False,
        attach=dict(
            neck=[0, NECK_Y, 0],
            shoulder_l=[-SHOULDER[0], SHOULDER[1], 0],
            shoulder_r=[SHOULDER[0], SHOULDER[1], 0],
        ),
        notes=notes + "waist (runner_pelvis.attach.waist). Lean and twist it here.",
    )

    # ---------------------------------------------------------------- head: face, hair, top bun
    def head_color(band: int, angle: float | None) -> str:
        if band >= 3:
            return "hair"  # crown, bangs line and the top cap
        if band == 2:
            return "skin" if between(angle, 20, 160) else "hair"  # face; sides and back are hair
        if band == 1:
            return "hair" if between(angle, 215, 325) else "skin"  # nape
        return "skin"

    m = loft(
        [
            sec(0.00, 0.07, 0.07, 0.06, dv=0.02),
            sec(0.04, 0.13, 0.13, 0.08, dv=0.02),
            sec(0.12, 0.165, 0.165, 0.09),
            sec(0.22, 0.17, 0.17, 0.09, dv=-0.005),
            sec(0.29, 0.15, 0.15, 0.09, dv=-0.01),
            sec(0.33, 0.10, 0.10, 0.07, dv=-0.01),
        ],
        head_color,
    )
    for x, y, tip in (
        (-0.09, 0.24, (-0.11, 0.17, 0.18)),
        (-0.02, 0.25, (-0.03, 0.18, 0.19)),
        (0.06, 0.245, (0.08, 0.175, 0.185)),
        (0.12, 0.23, (0.15, 0.16, 0.15)),
    ):
        m.add(spike((x, y, 0.155), tip, 0.035, "hair"))  # messy bangs
    for sgn in (-1, 1):
        m.add(
            spike((sgn * 0.15, 0.22, 0.02), (sgn * 0.185, 0.12, 0.04), 0.035, "hair")
        )  # side locks
        m.add(spike((sgn * 0.07, 0.2, -0.15), (sgn * 0.1, 0.09, -0.19), 0.028, "hair"))  # nape
        m.add(box(sgn * 0.168 - 0.012, 0.1, -0.02, sgn * 0.168 + 0.012, 0.16, 0.03, "skin"))  # ears
        # big eyes with a highlight
        m.add(box(sgn * 0.055 - 0.02, 0.12, 0.163, sgn * 0.055 + 0.02, 0.175, 0.172, "black"))
        m.add(box(sgn * 0.055 - 0.004, 0.158, 0.172, sgn * 0.055 + 0.012, 0.17, 0.174, "white"))
    # the top bun, its tie and two loose tufts
    m.add(
        loft(
            [
                *reversed(dome(0.385, 0.07, 0.065, 0.06, -1, dv=-0.03)),
                *dome(0.385, 0.07, 0.065, 0.06, +1, dv=-0.03),
            ],
            "hair",
        )
    )
    m.add(loft([circle(0.32, 0.05, dv=-0.025), circle(0.345, 0.05, dv=-0.025)], "teal"))
    m.add(spike((0.03, 0.43, -0.04), (0.06, 0.46, -0.1), 0.02, "hair"))
    m.add(spike((-0.03, 0.42, -0.05), (-0.07, 0.43, -0.11), 0.02, "hair"))
    register(
        "runner_head",
        "character",
        m,
        instanced=False,
        notes=notes + "top of the neck (runner_chest.attach.neck). Nod and turn about it.",
    )

    # ---------------------------------------------------------------- arm: sleeve, sleeve, fist
    def sleeve(cuff_bands: tuple[int, ...]) -> ColorFn:
        def pick(band: int, angle: float | None) -> str:
            if band in cuff_bands:
                return "black"
            # a light stripe down both sides of the sleeve, so one mesh serves either arm
            return "sign_white" if between(angle, -12, 12) or between(angle, 168, 192) else "shirt"

        return pick

    m = loft(
        limb(
            UPPER_ARM,
            0.078,
            [circle(0.0, 0.078), circle(-0.12, 0.074), circle(-UPPER_ARM, 0.064)],
            0.064,
        ),
        sleeve(()),
    )
    register(
        "runner_upper_arm",
        "character",
        m,
        instanced=False,
        attach=dict(elbow=[0, -UPPER_ARM, 0]),
        notes=notes + "shoulder; hangs down -Y. Swing it about X.",
    )

    m = loft(
        limb(
            FOREARM,
            0.061,
            [
                circle(0.0, 0.061),
                circle(-0.15, 0.06),
                circle(-0.17, 0.056),
                circle(-FOREARM + 0.01, 0.052),
            ],
            0.05,
        ),
        sleeve((5, 6, 7, 8, 9)),  # the ribbed cuff from 17 cm down
    )
    register(
        "runner_forearm",
        "character",
        m,
        instanced=False,
        attach=dict(wrist=[0, -FOREARM, 0]),
        notes=notes + "elbow (runner_upper_arm.attach.elbow). Bend it about X (forward only).",
    )

    m = loft(
        [
            sec(0.02, 0.025, 0.03, 0.02),
            sec(-0.02, 0.035, 0.045, 0.025),
            sec(-0.075, 0.04, 0.05, 0.025),
            sec(-0.10, 0.03, 0.04, 0.02),
        ],
        "skin",
    )
    m.add(
        loft(
            [circle(-0.025, 0.016, du=0.01, dv=0.045), circle(-0.07, 0.014, du=0.01, dv=0.05)],
            "skin",
        )
    )
    register(
        "runner_hand",
        "character",
        m,
        instanced=False,
        notes=notes + "wrist (runner_forearm.attach.wrist). A fist, thumb forward.",
    )

    # ---------------------------------------------------------------- leg: baggy cargo joggers
    m = loft(
        limb(
            THIGH,
            0.115,
            [circle(0.0, 0.115), sec(-0.2, 0.122, 0.128, 0.1), circle(-THIGH, 0.104)],
            0.104,
        ),
        "shirt",
    )
    for sgn in (-1, 1):  # cargo pockets on both sides, so one mesh serves either leg
        m.add(box(sgn * 0.118 - 0.012, -0.30, -0.055, sgn * 0.118 + 0.012, -0.15, 0.06, "charcoal"))
        m.add(
            box(sgn * 0.118 - 0.016, -0.17, -0.06, sgn * 0.118 + 0.016, -0.145, 0.065, "slate")
        )  # flap
    register(
        "runner_thigh",
        "character",
        m,
        instanced=False,
        attach=dict(knee=[0, -THIGH, 0]),
        notes=notes + "hip; hangs down -Y. Swing it about X.",
    )

    m = loft(
        limb(
            SHIN,
            0.1,
            [
                circle(0.0, 0.1),
                circle(-0.12, 0.106),
                circle(-0.255, 0.088),
                circle(-0.27, 0.068),
                circle(-0.32, 0.068),
            ],
            0.06,
        ),
        lambda band, _a: "charcoal" if band >= 6 else "shirt",  # the elastic ankle cuff
    )
    register(
        "runner_shin",
        "character",
        m,
        instanced=False,
        attach=dict(ankle=[0, -SHIN, 0]),
        notes=notes + "knee (runner_thigh.attach.knee). Bend it about X (backward only).",
    )

    def sneaker(band: int, angle: float | None) -> str:
        if band == 0 and between(angle, 45, 135):
            return "teal"  # heel tab
        if band in (2, 3) and between(angle, 60, 120):
            return "silver"  # laces
        return "shoes"

    sole_y = -ANKLE_Y
    m = loft(
        [
            sec(-0.075, 0.05, 0.04, 0.03, dv=sole_y + 0.025 + 0.04),
            sec(-0.06, 0.062, 0.055, 0.035, dv=sole_y + 0.025 + 0.055),
            sec(0.0, 0.068, 0.06, 0.035, dv=sole_y + 0.025 + 0.06),
            sec(0.07, 0.07, 0.035, 0.03, dv=sole_y + 0.025 + 0.035),
            sec(0.15, 0.064, 0.026, 0.024, dv=sole_y + 0.025 + 0.026),
            sec(0.185, 0.05, 0.018, 0.016, dv=sole_y + 0.025 + 0.018),
        ],
        sneaker,
        axis="z",
    )
    m.add(
        loft(
            [
                sec(-0.088, 0.052, 0.0145, 0.012, dv=sole_y + 0.0145),
                sec(-0.07, 0.074, 0.0145, 0.014, dv=sole_y + 0.0145),
                sec(0.15, 0.078, 0.0145, 0.014, dv=sole_y + 0.0145),
                sec(0.2, 0.052, 0.0145, 0.012, dv=sole_y + 0.0145),
            ],
            lambda _band, a: "charcoal" if between(a, 225, 315) else "warm_gray",  # tread
            axis="z",
        )
    )
    register(
        "runner_foot",
        "character",
        m,
        instanced=False,
        notes=notes
        + f"ankle (runner_shin.attach.ankle), {round(ANKLE_Y, 3)} m above the sole. Toe +Z.",
    )
