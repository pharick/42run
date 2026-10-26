"""Generate the HUD glyph meshes for the distance meter (M2.8): assets/hud/digit_0.obj ...
digit_9.obj and digit_m.obj.

Seven-segment digits as flat quads in the XY plane (z = 0, normal +Z, counter-clockwise seen
from +Z), one cell 0.6 wide x 1.0 high with the origin at the bottom-left, so a string of
glyphs is laid out by translating each one by its advance. UVs point at the palette's `white`
swatch, like every kit mesh, so the glyphs go through the same mesh + palette pipeline.

Run:  uv run tools/digits.py            # writes assets/hud/*.obj
"""

from __future__ import annotations

import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ASSETS = HERE.parent / "assets"
OUT = ASSETS / "hud"

CELL_W = 0.6
CELL_H = 1.0
THICK = 0.14
ADVANCE = 0.8  # recommended spacing between glyph origins (cell + gap)

# palette.png is 8 x 6 swatches; `white` sits at column 4, row 2 (see tools/kitgen.py).
PALETTE_COLS, PALETTE_ROWS = 8, 6
WHITE = (4, 2)
WHITE_UV = ((WHITE[0] + 0.5) / PALETTE_COLS, 1.0 - (WHITE[1] + 0.5) / PALETTE_ROWS)

Rect = tuple[float, float, float, float]  # x0, y0, x1, y1

# Standard seven-segment labels: a top, b top-right, c bottom-right, d bottom, e bottom-left,
# f top-left, g middle.
SEGMENTS: dict[str, Rect] = {
    "a": (0.0, CELL_H - THICK, CELL_W, CELL_H),
    "b": (CELL_W - THICK, CELL_H / 2, CELL_W, CELL_H),
    "c": (CELL_W - THICK, 0.0, CELL_W, CELL_H / 2),
    "d": (0.0, 0.0, CELL_W, THICK),
    "e": (0.0, 0.0, THICK, CELL_H / 2),
    "f": (0.0, CELL_H / 2, THICK, CELL_H),
    "g": (0.0, CELL_H / 2 - THICK / 2, CELL_W, CELL_H / 2 + THICK / 2),
}

DIGITS: dict[str, str] = {
    "0": "abcdef",
    "1": "bc",
    "2": "abged",
    "3": "abgcd",
    "4": "fgbc",
    "5": "afgcd",
    "6": "afgedc",
    "7": "abc",
    "8": "abcdefg",
    "9": "abcdfg",
}

# A lower-case m: three uprights joined by a bar, 0.6 of the cell height.
M_HEIGHT = 0.6 * CELL_H
M_RECTS: list[Rect] = [
    (0.0, 0.0, THICK, M_HEIGHT),
    (CELL_W / 2 - THICK / 2, 0.0, CELL_W / 2 + THICK / 2, M_HEIGHT),
    (CELL_W - THICK, 0.0, CELL_W, M_HEIGHT),
    (0.0, M_HEIGHT - THICK, CELL_W, M_HEIGHT),
]


def write_glyph(path: Path, name: str, rects: list[Rect]) -> tuple[int, int]:
    """One OBJ per glyph: deduplicated vertices, one uv, one normal, two triangles per rect."""
    verts: list[tuple[float, float]] = []
    index: dict[tuple[float, float], int] = {}
    faces: list[tuple[int, int, int]] = []

    def vid(x: float, y: float) -> int:
        key = (round(x, 5), round(y, 5))
        if key not in index:
            index[key] = len(verts) + 1
            verts.append(key)
        return index[key]

    for x0, y0, x1, y1 in rects:
        a, b, c, d = vid(x0, y0), vid(x1, y0), vid(x1, y1), vid(x0, y1)
        faces.append((a, b, c))  # counter-clockwise seen from +Z
        faces.append((a, c, d))

    lines = [f"# 42run HUD glyph - {name} (tools/digits.py)", f"o {name}"]
    lines.extend(f"v {x:.5f} {y:.5f} 0.00000" for x, y in verts)
    lines.append(f"vt {WHITE_UV[0]:.5f} {WHITE_UV[1]:.5f}")
    lines.append("vn 0.0000 0.0000 1.0000")
    lines.extend(f"f {a}/1/1 {b}/1/1 {c}/1/1" for a, b, c in faces)
    path.write_text("\n".join(lines) + "\n")
    return len(verts), len(faces)


def main(argv: list[str]) -> int:
    if len(argv) > 1:
        print(__doc__)
        return 2
    OUT.mkdir(parents=True, exist_ok=True)
    total_faces = 0
    for digit, segments in DIGITS.items():
        rects = [SEGMENTS[s] for s in segments]
        nv, nf = write_glyph(OUT / f"digit_{digit}.obj", f"digit_{digit}", rects)
        total_faces += nf
        print(f"digit_{digit}.obj: {nv} vertices, {nf} triangles")
    nv, nf = write_glyph(OUT / "digit_m.obj", "digit_m", M_RECTS)
    total_faces += nf
    print(f"digit_m.obj: {nv} vertices, {nf} triangles")
    print(
        f"{OUT.relative_to(ASSETS.parent)}: 11 glyphs, {total_faces} triangles, advance {ADVANCE}"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
