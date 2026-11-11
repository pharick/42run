"""Generate the HUD glyph meshes: assets/hud/digit_0.obj ... digit_9.obj and digit_m.obj for
the distance meter (M2.8), letter_a.obj ... letter_z.obj for the menu screens (M4.7).

Flat quads in the XY plane (z = 0, normal +Z, counter-clockwise seen from +Z), one cell 0.6
wide x 1.0 high with the origin at the bottom-left, so a string of glyphs is laid out by
translating each one by its advance. The digits are seven-segment; the letters are capitals
on a 5 x 7 dot matrix that fills the same cell, a pixel 0.12 wide against the 0.14 segment, so
both read as one face. UVs point at the palette's `white` swatch, like every kit mesh, so the
glyphs go through the same mesh + palette pipeline.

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

# Capitals on a 5 x 7 dot matrix, top row first; `#` is a lit pixel.
FONT_COLS, FONT_ROWS = 5, 7
LETTERS: dict[str, tuple[str, ...]] = {
    "a": (".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"),
    "b": ("####.", "#...#", "#...#", "####.", "#...#", "#...#", "####."),
    "c": (".###.", "#...#", "#....", "#....", "#....", "#...#", ".###."),
    "d": ("####.", "#...#", "#...#", "#...#", "#...#", "#...#", "####."),
    "e": ("#####", "#....", "#....", "####.", "#....", "#....", "#####"),
    "f": ("#####", "#....", "#....", "####.", "#....", "#....", "#...."),
    "g": (".###.", "#...#", "#....", "#.###", "#...#", "#...#", ".###."),
    "h": ("#...#", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"),
    "i": (".###.", "..#..", "..#..", "..#..", "..#..", "..#..", ".###."),
    "j": ("..###", "...#.", "...#.", "...#.", "...#.", "#..#.", ".##.."),
    "k": ("#...#", "#..#.", "#.#..", "##...", "#.#..", "#..#.", "#...#"),
    "l": ("#....", "#....", "#....", "#....", "#....", "#....", "#####"),
    "m": ("#...#", "##.##", "#.#.#", "#.#.#", "#...#", "#...#", "#...#"),
    "n": ("#...#", "##..#", "#.#.#", "#..##", "#...#", "#...#", "#...#"),
    "o": (".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."),
    "p": ("####.", "#...#", "#...#", "####.", "#....", "#....", "#...."),
    "q": (".###.", "#...#", "#...#", "#...#", "#.#.#", "#..#.", ".##.#"),
    "r": ("####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#"),
    "s": (".####", "#....", "#....", ".###.", "....#", "....#", "####."),
    "t": ("#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.."),
    "u": ("#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."),
    "v": ("#...#", "#...#", "#...#", "#...#", "#...#", ".#.#.", "..#.."),
    "w": ("#...#", "#...#", "#...#", "#.#.#", "#.#.#", "##.##", "#...#"),
    "x": ("#...#", "#...#", ".#.#.", "..#..", ".#.#.", "#...#", "#...#"),
    "y": ("#...#", "#...#", ".#.#.", "..#..", "..#..", "..#..", "..#.."),
    "z": ("#####", "....#", "...#.", "..#..", ".#...", "#....", "#####"),
}


def matrix_rects(rows: tuple[str, ...]) -> list[Rect]:
    """The lit pixels of a dot matrix as rects: runs along a row, merged down equal columns."""
    if len(rows) != FONT_ROWS or any(len(row) != FONT_COLS for row in rows):
        raise ValueError(f"a letter is {FONT_ROWS} rows of {FONT_COLS}: {rows!r}")
    pixel_w, pixel_h = CELL_W / FONT_COLS, CELL_H / FONT_ROWS
    open_runs: dict[tuple[int, int], int] = {}  # (first column, end column) -> first row
    spans: list[tuple[int, int, int, int]] = []  # first column, end column, first row, end row
    for r in range(FONT_ROWS + 1):
        runs: set[tuple[int, int]] = set()
        if r < FONT_ROWS:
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
    return [
        (c0 * pixel_w, CELL_H - r1 * pixel_h, c1 * pixel_w, CELL_H - r0 * pixel_h)
        for c0, c1, r0, r1 in spans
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
    for letter, rows in LETTERS.items():
        nv, nf = write_glyph(OUT / f"letter_{letter}.obj", f"letter_{letter}", matrix_rects(rows))
        total_faces += nf
        print(f"letter_{letter}.obj: {nv} vertices, {nf} triangles")
    glyphs = len(DIGITS) + 1 + len(LETTERS)
    print(
        f"{OUT.relative_to(ASSETS.parent)}: {glyphs} glyphs, {total_faces} triangles, "
        f"advance {ADVANCE}"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
