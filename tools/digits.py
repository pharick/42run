"""Generate the HUD glyph meshes: assets/hud/digit_0.obj ... digit_9.obj and digit_m.obj for
the distance meter (M2.8), letter_a.obj ... letter_z.obj for the menu screens (M4.7).

Flat triangles in the XY plane (z = 0, normal +Z, counter-clockwise seen from +Z), one cell 0.6
wide x 1.0 high with the origin at the bottom-left, so a string of glyphs is laid out by
translating each one by its advance. UVs point at the palette's `white` swatch, like every kit
mesh, so the glyphs go through the same mesh + palette pipeline.

The face follows the official 42 logo: the logo is drawn on a square grid, strokes one cell
wide, and its corners and diagonals are half cells cut at 45 degrees. Every glyph here is a
3 x 5 grid of 0.2 m cells (3 x 3 for the lower-case m) and every cell is one of:

    #  full          .  empty
    L  lower-left half      J  lower-right half      (the hypotenuse runs corner to corner)
    F  upper-left half      7  upper-right half
    V  all but the top wedge (L + J)    v  the top wedge only (a point hanging down)
    H  all but the bottom wedge (F + 7) A  the bottom wedge only (a point standing up)
    >  all but the left wedge (a notch cut into the left side)
    <  all but the right wedge (a notch cut into the right side)

so the font's "4" is the logo's own shape. Full cells merge into rects.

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
ADVANCE = 0.8  # recommended spacing between glyph origins (cell + gap)
FONT_COLS, FONT_ROWS = 3, 5
UNIT = CELL_W / FONT_COLS  # 0.2: square grid cells, as in the logo
assert abs(UNIT * FONT_ROWS - CELL_H) < 1e-9

# palette.png is 8 x 6 swatches; `white` sits at column 4, row 2 (see tools/kitgen.py).
PALETTE_COLS, PALETTE_ROWS = 8, 6
WHITE = (4, 2)
WHITE_UV = ((WHITE[0] + 0.5) / PALETTE_COLS, 1.0 - (WHITE[1] + 0.5) / PALETTE_ROWS)

Rect = tuple[float, float, float, float]  # x0, y0, x1, y1
Point = tuple[float, float]
Tri = tuple[Point, Point, Point]  # counter-clockwise

# The partial cells as triangles in cell units (0..1, y up), each counter-clockwise.
_C = (0.5, 0.5)
CELL_TRIS: dict[str, tuple[Tri, ...]] = {
    "L": (((0, 0), (1, 0), (0, 1)),),
    "J": (((0, 0), (1, 0), (1, 1)),),
    "F": (((0, 0), (1, 1), (0, 1)),),
    "7": (((1, 0), (1, 1), (0, 1)),),
    "v": (((0, 1), _C, (1, 1)),),
    "A": (((0, 0), (1, 0), _C),),
    "V": (((0, 0), (1, 0), _C), ((0, 0), _C, (0, 1)), ((1, 0), (1, 1), _C)),
    "H": (((0, 1), _C, (1, 1)), ((0, 0), _C, (0, 1)), ((1, 0), (1, 1), _C)),
    ">": (((0, 0), (1, 0), _C), ((1, 0), (1, 1), _C), ((0, 1), _C, (1, 1))),
    "<": (((0, 0), (1, 0), _C), ((0, 0), _C, (0, 1)), ((0, 1), _C, (1, 1))),
}

# Top row first. The 4 is the logo's: a 45-degree stroke into a bar and a stem. The 2 keeps the
# logo's diagonal but takes the cut corners of 0, 3 and 8 (the logo's cut ends read as notches
# at 3 cells wide). An outer corner is cut by the half cell that keeps the inside: J top-left,
# L top-right, 7 bottom-left, F bottom-right. The 8 is pinched at the waist (> and <): on this
# grid it would otherwise differ from the 0 by one cell, and 1782 read as 1702 on the menu.
DIGITS: dict[str, tuple[str, ...]] = {
    "0": ("J#L", "#.#", "#.#", "#.#", "7#F"),
    "1": ("J#.", ".#.", ".#.", ".#.", ".#."),
    "2": ("J#L", "..#", ".JF", "JF.", "###"),
    "3": ("J#L", "..#", ".##", "..#", "7#F"),
    "4": (".JF", "JF.", "###", "..#", "..#"),
    "5": ("###", "#..", "##L", "..#", "7#F"),
    "6": ("J##", "#..", "##L", "#.#", "7#F"),
    "7": ("###", "..#", ".JF", ".#.", ".#."),
    "8": ("J#L", "#.#", ">#<", "#.#", "7#F"),
    "9": ("J#L", "#.#", "7##", "..#", "7#F"),
}

# The meter's unit: a lower-case m, three rows (0.6 of the cell height), the middle stroke a V.
M_ROWS: tuple[str, ...] = ("#V#", "#v#", "#.#")

LETTERS: dict[str, tuple[str, ...]] = {
    "a": ("J#L", "#.#", "###", "#.#", "#.#"),
    "b": ("##L", "#.#", "##<", "#.#", "##F"),  # notched like the 8, flat on the left
    "c": ("J##", "#..", "#..", "#..", "7##"),
    "d": ("##L", "#.#", "#.#", "#.#", "##F"),
    "e": ("###", "#..", "##.", "#..", "###"),
    "f": ("###", "#..", "##.", "#..", "#.."),
    "g": ("J##", "#..", "#.#", "#.#", "7##"),
    "h": ("#.#", "#.#", "###", "#.#", "#.#"),
    "i": ("###", ".#.", ".#.", ".#.", "###"),
    "j": ("..#", "..#", "..#", "#.#", "7#F"),
    "k": ("#JF", "#F.", "#..", "#L.", "#7L"),
    "l": ("#..", "#..", "#..", "#..", "###"),
    "m": ("#V#", "#v#", "#.#", "#.#", "#.#"),
    "n": ("#.#", "#L#", "#7#", "#.#", "#.#"),
    "o": ("J#L", "#.#", "#.#", "#.#", "7#F"),
    "p": ("##L", "#.#", "##F", "#..", "#.."),
    "q": ("J#L", "#.#", "#.#", "#7#", "7##"),  # a tail in the counter: an O is one cut corner away
    "r": ("##L", "#.#", "##F", "#L.", "#7L"),
    "s": ("J##", "#..", "7#L", "..#", "##F"),
    "t": ("###", ".#.", ".#.", ".#.", ".#."),
    "u": ("#.#", "#.#", "#.#", "#.#", "7#F"),
    "v": ("#.#", "#.#", "#.#", "7VF", ".#."),
    "w": ("#.#", "#.#", "#.#", "#A#", "#H#"),
    "x": ("#.#", "7VF", ".#.", "JHL", "#.#"),
    "y": ("#.#", "7VF", ".#.", ".#.", ".#."),
    "z": ("###", "..#", ".JF", "JF.", "###"),
}


def glyph_shapes(rows: tuple[str, ...]) -> tuple[list[Rect], list[Tri]]:
    """A grid glyph (top row first, cells as in the module docstring) as rects and triangles in
    cell space: runs of full cells along a row, merged down equal columns, plus the half cells."""
    if any(len(row) != FONT_COLS for row in rows) or len(rows) > FONT_ROWS:
        raise ValueError(f"a glyph is at most {FONT_ROWS} rows of {FONT_COLS}: {rows!r}")
    unknown = {c for row in rows for c in row} - set(CELL_TRIS) - {"#", "."}
    if unknown:
        raise ValueError(f"unknown cell codes {sorted(unknown)} in {rows!r}")
    height = len(rows)
    open_runs: dict[tuple[int, int], int] = {}  # (first column, end column) -> first row
    spans: list[tuple[int, int, int, int]] = []  # first column, end column, first row, end row
    for r in range(height + 1):
        runs: set[tuple[int, int]] = set()
        if r < height:
            c = 0
            while c < FONT_COLS:
                if rows[r][c] != "#":
                    c += 1
                    continue
                start = c
                while c < FONT_COLS and rows[r][c] == "#":
                    c += 1
                runs.add((start, c))
        for run in [run for run in open_runs if run not in runs]:
            spans.append((run[0], run[1], open_runs.pop(run), r))
        for run in runs:
            open_runs.setdefault(run, r)
    spans.sort(key=lambda s: (s[2], s[0]))
    rects = [
        (c0 * UNIT, (height - r1) * UNIT, c1 * UNIT, (height - r0) * UNIT)
        for c0, c1, r0, r1 in spans
    ]
    tris: list[Tri] = []
    for r, row in enumerate(rows):
        for c, code in enumerate(row):
            ox, oy = c * UNIT, (height - 1 - r) * UNIT
            for tri in CELL_TRIS.get(code, ()):
                a, b, d = ((ox + px * UNIT, oy + py * UNIT) for px, py in tri)
                tris.append((a, b, d))
    return rects, tris


def write_glyph(
    path: Path, name: str, rects: list[Rect], tris: list[Tri] | None = None
) -> tuple[int, int]:
    """One OBJ per glyph: deduplicated vertices, one uv, one normal, two triangles per rect and
    the given counter-clockwise triangles."""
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
    for p, q, r in tris or []:
        faces.append((vid(*p), vid(*q), vid(*r)))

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
    glyphs_out = [(f"digit_{d}", rows) for d, rows in DIGITS.items()]
    glyphs_out.append(("digit_m", M_ROWS))
    glyphs_out += [(f"letter_{c}", rows) for c, rows in LETTERS.items()]
    for name, rows in glyphs_out:
        rects, tris = glyph_shapes(rows)
        nv, nf = write_glyph(OUT / f"{name}.obj", name, rects, tris)
        total_faces += nf
        print(f"{name}.obj: {nv} vertices, {nf} triangles")
    glyphs = len(DIGITS) + 1 + len(LETTERS)
    print(
        f"{OUT.relative_to(ASSETS.parent)}: {glyphs} glyphs, {total_faces} triangles, "
        f"advance {ADVANCE}"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
