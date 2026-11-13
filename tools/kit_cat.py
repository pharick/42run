"""
The kitten v2: a twelve-part, eighteen-instance cat from the concept sheet (docs/42run_concept.png).
Imported by kitgen.build_kit() after the runner.

It sits beside the three-part v1 cat (`cat_body`, `cat_head`, `cat_tail`) until the game's
companion rig moves to these parts (PLAN.md, M4.16). Built like the runner v3 (`kit_runner.py`,
whose loft helpers it shares): every part faces +Z with its pivot at the joint it turns about, and
each end that meets another part is a low-poly dome centred on the shared pivot, so a bent joint
stays closed at any angle.

Hierarchy (sockets are `attach` points on the parent, model space, m):

    kitten_hips                root, pivot = hip joints' centre, 0.22 m above the paws
      waist  -> kitten_chest   pivot = waist; ribcage, chest fluff, neck, collar
        neck       -> kitten_head
        shoulder_l -> kitten_upper_arm -> elbow -> kitten_forearm -> wrist -> kitten_front_paw
        shoulder_r -> (the same three parts)
      hip_l  -> kitten_thigh -> knee -> kitten_shank -> hock -> kitten_hind_paw
      hip_r  -> (the same three parts)
      tail   -> kitten_tail_base -> mid -> kitten_tail_mid -> tip -> kitten_tail_tip

With every angle zero the legs hang straight down and the tail stands straight up; the reference
poses (`CAT_POSES` in blender_render.py) bend them.
"""

from kit_runner import ROUND, between, circle, dome, limb, loft, sec, spike
from kitgen import RX, RY, RZ, Mesh, T, box, register

# --------------------------------------------------------------------------- dimensions (m)
ROOT_H = 0.22  # hip joints above the paws, legs straight
HIP_X = 0.05  # hip joints either side of the root
WAIST = (0.035, 0.075)  # y, z of the chest pivot from the hips
SHOULDER = (0.044, -0.035, 0.105)  # x, y, z of the shoulder joints from the waist (level with hips)
NECK = (0.08, 0.12)  # y, z of the head pivot from the waist
TAIL = (0.05, -0.08)  # y, z of the tail root from the hips
THIGH = 0.09  # hip to knee
SHANK = 0.085  # knee to hock
HOCK_H = ROOT_H - THIGH - SHANK  # hock above the floor, 0.045
UPPER_ARM = 0.085  # shoulder to elbow
FOREARM = 0.095  # elbow to wrist
WRIST_H = ROOT_H - UPPER_ARM - FOREARM  # wrist above the floor, 0.04
TAIL_SEG = (0.10, 0.09, 0.09)  # base, mid, tip lengths

FUR = "cat"
BIB = "chair_black"  # the lighter brown-black of the chest, muzzle and belly
TOES = "tea_cream"  # the cream socks


def toe_paw(height: float, length: float, color_top: str = FUR) -> Mesh:
    """A pastern from a pivot at 0 down to a round toe blob on the floor at -`height`, toes +Z."""
    m = loft(
        [
            *reversed(dome(0.0, 0.019, 0.019, ROUND * 0.019, +1)),
            circle(-0.5 * height, 0.018),
            circle(-height + 0.022, 0.019),
        ],
        color_top,
    )
    floor = -height
    m.add(
        loft(
            [
                *reversed(dome(-0.012, 0.022, 0.014, 0.012, -1, dv=floor + 0.014)),
                sec(0.0, 0.024, 0.017, 0.014, dv=floor + 0.017),
                sec(length - 0.03, 0.026, 0.015, 0.013, dv=floor + 0.015),
                *dome(length - 0.03, 0.026, 0.015, 0.013, +1, dv=floor + 0.015),
            ],
            TOES,
            axis="z",
        )
    )
    return m


def build_cat_kit():
    notes = "Kitten v2 (concept sheet). Faces +Z; pivot = "

    # ---------------------------------------------------------------- hips: rump and belly
    def belly(band: int, angle: float | None) -> str:
        return BIB if 0 <= band <= 3 and between(angle, 240, 300) else FUR

    m = loft(
        [
            *reversed(dome(-0.05, 0.07, 0.072, 0.054, -1, dv=0.042)),
            sec(-0.01, 0.08, 0.08, 0.06, dv=0.038),
            sec(0.04, 0.076, 0.082, 0.058, dv=0.032),
            sec(WAIST[1] + 0.03, 0.07, 0.08, 0.054, dv=0.035),
        ],
        belly,
        axis="z",
    )
    register(
        "kitten_hips",
        "character",
        m,
        instanced=False,
        attach=dict(
            waist=[0, WAIST[0], WAIST[1]],
            hip_l=[-HIP_X, 0, 0],
            hip_r=[HIP_X, 0, 0],
            tail=[0, TAIL[0], TAIL[1]],
        ),
        notes=notes + f"hip joints' centre, {ROOT_H} m above the paws. Root of the kitten v2 rig.",
    )

    # ---------------------------------------------------------------- chest: ribcage, neck, collar
    def chest_color(band: int, angle: float | None) -> str:
        if band >= 3 and (angle is None or between(angle, 200, 340)):
            return BIB  # the fluffy front and the underside of the chest
        return FUR

    m = loft(
        [
            sec(-0.06, 0.068, 0.076, 0.052),
            sec(0.0, 0.074, 0.082, 0.056, dv=-0.004),
            sec(0.07, 0.072, 0.086, 0.056, dv=-0.008),
            sec(0.11, 0.064, 0.08, 0.05, dv=-0.004),
            *dome(0.11, 0.064, 0.08, 0.05, +1, dv=-0.004),
        ],
        chest_color,
        axis="z",
    )
    for x, y, z, tip in (  # chest fluff
        (0.0, -0.02, 0.16, (0.0, -0.06, 0.18)),
        (-0.028, -0.01, 0.155, (-0.04, -0.05, 0.172)),
        (0.028, -0.01, 0.155, (0.04, -0.05, 0.172)),
    ):
        m.add(spike((x, y, z), tip, 0.026, BIB))
    # the neck rises forward to the head pivot, tilted 35 degrees from upright
    neck = loft(
        [circle(-0.07, 0.05), circle(0.0, 0.045), *dome(0.0, 0.045, 0.045, ROUND * 0.045, +1)],
        FUR,
    )
    m.add(neck, T(0, NECK[0], NECK[1]) @ RX(35))
    collar = loft([circle(-0.04, 0.054), circle(-0.024, 0.054)], "teal")
    m.add(collar, T(0, NECK[0], NECK[1]) @ RX(35))
    tag = loft(  # a silver tag hanging under the chin, below the collar's front
        [circle(-0.004, 0.014), circle(0.004, 0.014)],
        "silver",
        axis="z",
    )
    m.add(tag, T(0, NECK[0], NECK[1]) @ RX(35) @ T(0, -0.05, 0.058))
    register(
        "kitten_chest",
        "character",
        m,
        instanced=False,
        attach=dict(
            neck=[0, NECK[0], NECK[1]],
            shoulder_l=[-SHOULDER[0], SHOULDER[1], SHOULDER[2]],
            shoulder_r=[SHOULDER[0], SHOULDER[1], SHOULDER[2]],
        ),
        notes=notes + "waist (kitten_hips.attach.waist). Arch and stretch the back here.",
    )

    # ---------------------------------------------------------------- head: big eyes, big ears
    m = loft(
        [
            *reversed(dome(-0.01, 0.08, 0.07, 0.06, -1, dv=0.065)),
            sec(0.03, 0.088, 0.072, 0.064, dv=0.064),
            sec(0.065, 0.082, 0.066, 0.058, dv=0.062),
            sec(0.088, 0.066, 0.056, 0.048, dv=0.062),
            sec(0.1, 0.05, 0.044, 0.036, dv=0.062),
        ],
        FUR,
        axis="z",
    )
    m.add(  # muzzle and chin
        loft(
            [
                sec(0.08, 0.034, 0.024, 0.02, dv=0.032),
                sec(0.11, 0.03, 0.021, 0.018, dv=0.032),
                sec(0.118, 0.022, 0.015, 0.012, dv=0.034),
            ],
            BIB,
            axis="z",
        )
    )
    m.add(box(-0.008, 0.044, 0.116, 0.008, 0.054, 0.122, "terracotta"))  # nose
    for sgn in (-1, 1):
        # amber eyes with a slit pupil and a highlight, on the flat of the face
        m.add(
            loft(
                [
                    sec(0.096, 0.021, 0.024, 0.016, du=sgn * 0.031, dv=0.074),
                    sec(0.104, 0.021, 0.024, 0.016, du=sgn * 0.031, dv=0.074),
                ],
                "gold",
                axis="z",
            )
        )
        m.add(box(sgn * 0.031 - 0.005, 0.058, 0.104, sgn * 0.031 + 0.005, 0.09, 0.107, "black"))
        m.add(box(sgn * 0.024 - 0.004, 0.081, 0.107, sgn * 0.024 + 0.004, 0.089, 0.108, "white"))
        # ears: a tall pyramid lofted up Y, its front face the darker inner ear
        ear = loft(
            [
                sec(0.0, 0.036, 0.016, 0.006),
                sec(0.045, 0.024, 0.011, 0.004),
                sec(0.085, 0.004, 0.003, 0.001),
            ],
            lambda band, a: "hair" if band >= 0 and between(a, 50, 130) else FUR,
        )
        m.add(ear, T(sgn * 0.05, 0.115, 0.02) @ RZ(-sgn * 18) @ RX(-8))
        # cheek fluff, two tufts a side
        m.add(spike((sgn * 0.075, 0.045, 0.05), (sgn * 0.105, 0.028, 0.055), 0.022, FUR))
        m.add(spike((sgn * 0.068, 0.028, 0.04), (sgn * 0.092, 0.008, 0.045), 0.02, FUR))
    m.add(spike((0.0, 0.125, 0.0), (0.0, 0.145, -0.015), 0.02, FUR))  # a tuft on the crown
    register(
        "kitten_head",
        "character",
        m,
        instanced=False,
        notes=notes + "top of the neck (kitten_chest.attach.neck). Nod and turn about it.",
    )

    # ---------------------------------------------------------------- front leg
    m = loft(
        limb(
            UPPER_ARM,
            0.034,
            [
                sec(0.0, 0.03, 0.04, 0.025),
                sec(-0.045, 0.027, 0.032, 0.021),
                circle(-UPPER_ARM, 0.022),
            ],
            0.022,
        ),
        FUR,
    )
    register(
        "kitten_upper_arm",
        "character",
        m,
        instanced=False,
        attach=dict(elbow=[0, -UPPER_ARM, 0]),
        notes=notes + "shoulder; hangs down -Y. Swing it about X.",
    )

    m = loft(
        limb(FOREARM, 0.022, [circle(0.0, 0.022), circle(-FOREARM, 0.018)], 0.018),
        FUR,
    )
    register(
        "kitten_forearm",
        "character",
        m,
        instanced=False,
        attach=dict(wrist=[0, -FOREARM, 0]),
        notes=notes + "elbow (kitten_upper_arm.attach.elbow). Bends forward only (negative).",
    )

    register(
        "kitten_front_paw",
        "character",
        toe_paw(WRIST_H, 0.06),
        instanced=False,
        notes=notes
        + f"wrist (kitten_forearm.attach.wrist), {round(WRIST_H, 3)} m above the floor. Toes +Z.",
    )

    # ---------------------------------------------------------------- hind leg
    m = loft(
        limb(
            THIGH,
            0.05,
            [
                sec(0.0, 0.042, 0.056, 0.034),
                sec(-0.045, 0.034, 0.044, 0.028),
                circle(-THIGH, 0.024),
            ],
            0.024,
        ),
        FUR,
    )
    register(
        "kitten_thigh",
        "character",
        m,
        instanced=False,
        attach=dict(knee=[0, -THIGH, 0]),
        notes=notes + "hip; hangs down -Y. Swing it about X.",
    )

    m = loft(limb(SHANK, 0.023, [circle(0.0, 0.023), circle(-SHANK, 0.018)], 0.018), FUR)
    register(
        "kitten_shank",
        "character",
        m,
        instanced=False,
        attach=dict(hock=[0, -SHANK, 0]),
        notes=notes + "knee (kitten_thigh.attach.knee). Bends backward (positive).",
    )

    register(
        "kitten_hind_paw",
        "character",
        toe_paw(HOCK_H, 0.065),
        instanced=False,
        notes=notes
        + f"hock (kitten_shank.attach.hock), {round(HOCK_H, 3)} m above the floor. Toes +Z.",
    )

    # ---------------------------------------------------------------- tail: three links up +Y
    def tail_link(length: float, r0: float, r1: float, body=None) -> Mesh:
        sections = limb(length, r0, body or [circle(0.0, r0), circle(-length, r1)], r1)
        return Mesh().add(loft(sections, FUR), RX(180))  # limb() hangs down; the tail stands up

    register(
        "kitten_tail_base",
        "character",
        tail_link(TAIL_SEG[0], 0.026, 0.021),
        instanced=False,
        attach=dict(mid=[0, TAIL_SEG[0], 0]),
        notes=notes + "tail root (kitten_hips.attach.tail); stands up +Y. Sweep it about X and Z.",
    )
    register(
        "kitten_tail_mid",
        "character",
        tail_link(TAIL_SEG[1], 0.021, 0.019),
        instanced=False,
        attach=dict(tip=[0, TAIL_SEG[1], 0]),
        notes=notes + "kitten_tail_base.attach.mid; stands up +Y.",
    )
    tip = tail_link(
        TAIL_SEG[2],
        0.019,
        0.012,
        [circle(0.0, 0.019), circle(-0.045, 0.026), circle(-TAIL_SEG[2] + 0.01, 0.018)],
    )
    for ang in (0, 120, 240):  # a fluffy end
        tip.add(spike((0.0, 0.045, 0.018), (0.0, 0.07, 0.034), 0.012, FUR), RY(ang))
    register(
        "kitten_tail_tip",
        "character",
        tip,
        instanced=False,
        notes=notes + "kitten_tail_mid.attach.tip; stands up +Y, a fluffy end.",
    )
