"""Pack Mint's eight portraits into the picture atlas of the interface (M4.18a).

The sources are the paintings in docs/portraits/: 1024 pixels square, opaque, each on a flat
background that carries the mood. The atlas is assets/images/portraits.bmp, the interface's
picture atlas: COLUMNS x ROWS cells of CELL pixels, the faces in alphabetical order, row by
row from the top-left:

    focus  grin   ouch  panic
    smug   teary  wow   yikes

The game's Face enum spells the same order, so a face's cell follows from its index and no
metrics file is written. In GL texture coordinates, where y counts from the bottom row:

    x = column * CELL, y = (ROWS - 1 - row) * CELL, CELL wide and high, over the atlas' size

There is no gutter between cells. The backgrounds are flat, so the game insets a cell by half
a texel and linear filtering never reaches the neighbour.

A 24-bit BMP, because that is what the engine's own loader reads. A framed face gets its cut
corners from the quad's shape in ui.frag, so the atlas needs no alpha channel.

Run:  uv run tools/portraits.py
"""

from __future__ import annotations

import sys

from PIL import Image

from common import ASSETS, REPO
from png2bmp import check as check_bmp

SOURCES = REPO / "docs" / "portraits"
ATLAS = ASSETS / "images" / "portraits.bmp"
# Alphabetical; game::Face has the same order.
FACES = ("focus", "grin", "ouch", "panic", "smug", "teary", "wow", "yikes")
COLUMNS = 4
ROWS = 2
CELL = 256  # pixels; a face is about 105 pixels high on a 900 pixel window, 210 on a 4K one


def load(name: str) -> Image.Image:
    """One painting, checked to be what the atlas assumes: square and opaque."""
    path = SOURCES / f"{name}.png"
    if not path.is_file():
        raise SystemExit(f"{path.relative_to(REPO)}: no such painting")
    image = Image.open(path)
    if image.width != image.height:
        raise SystemExit(f"{path.relative_to(REPO)}: {image.width} x {image.height}, not square")
    # A histogram of the alpha channel: any count below 255 is a pixel that lets light through.
    if image.mode == "RGBA" and sum(image.getchannel("A").histogram()[:255]) > 0:
        raise SystemExit(f"{path.relative_to(REPO)}: has transparent pixels; the atlas is opaque")
    return image.convert("RGB")


def build() -> Image.Image:
    """The atlas: each painting scaled to its cell."""
    found = sorted(p.stem for p in SOURCES.glob("*.png"))
    if found != sorted(FACES):
        raise SystemExit(f"docs/portraits: expected {sorted(FACES)}, found {found}")
    atlas = Image.new("RGB", (COLUMNS * CELL, ROWS * CELL))
    for index, name in enumerate(FACES):
        cell = load(name).resize((CELL, CELL), Image.Resampling.LANCZOS)
        atlas.paste(cell, ((index % COLUMNS) * CELL, (index // COLUMNS) * CELL))
    return atlas


def main() -> int:
    if len(sys.argv) != 1:
        print(__doc__)
        return 2
    if len(FACES) != COLUMNS * ROWS:
        raise SystemExit(f"portraits: {len(FACES)} faces do not fill {COLUMNS} x {ROWS} cells")
    atlas = build()
    ATLAS.parent.mkdir(parents=True, exist_ok=True)
    atlas.save(ATLAS, "BMP")
    check_bmp(ATLAS)
    print(
        f"{ATLAS.relative_to(REPO)}: {len(FACES)} faces, {COLUMNS} x {ROWS} cells of {CELL}, "
        f"{atlas.width} x {atlas.height}, 24 bpp, {ATLAS.stat().st_size} bytes"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
