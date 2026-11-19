"""Turn the skyline picture into the mask the sky shader reads (M4.11b).

The source is docs/skyline/source.png, drawn by an image generator from the brief in
docs/skyline/README.md: a flat Bangkok skyline in three tones, a far row of towers in mid gray
and a near row of temples in black on white, standing on the picture's bottom edge.

The sky's colours change through the day, so the game does not show the picture itself. It
reads three masks from it, one per channel of assets/images/skyline.bmp, and colours them
from the sky of the hour:

    red    everything built, far row and near row alike: 255 solid, 0 open sky
    green  the near row alone
    blue   lit windows, on the far row's towers only; the game turns them up at night

Red is never under green, so the shader lays the far colour by red and the near colour over
it by green. The strip covers ARC degrees of the horizon, with its middle straight down the
track, and TOP degrees up from the horizon at its bottom row; both ends of the source are
bare ground at one height, so the strip repeats round the horizon with no seam. In GL texture
coordinates, where v counts from the bottom row:

    u = angle round the vertical axis / ARC + 0.5, wrapped to 0..1
    v = elevation / TOP; no skyline outside 0..1

A 24-bit BMP, because that is what the engine's own loader reads. The masks are data, not
colour: the loader's plain RGB8 is right for them.

Run:  uv run tools/skyline.py
"""

from __future__ import annotations

import sys

import numpy as np
from PIL import Image, ImageFilter

from common import ASSETS, REPO
from png2bmp import check as check_bmp

SOURCE = REPO / "docs" / "skyline" / "source.png"
MASK = ASSETS / "images" / "skyline.bmp"
ARC = 90.0  # degrees of the horizon the strip covers; the shader repeats it four times round
TOP = 15.0  # degrees above the horizon at the strip's top row
WIDTH = 2048  # pixels; 23 a degree, about what a 1440-pixel-high window shows
HEIGHT = round(WIDTH * TOP / ARC)  # 341: the same scale up as across

# Tones of the source, as shares of white. Between the pairs a pixel is an edge, and its mask
# is the share of the way: the source's own soft edges become the masks'.
BUILT_FULL, BUILT_NONE = 0.65, 0.90  # the far row's gray is about 0.53, with noise round it
NEAR_FULL, NEAR_NONE = 0.15, 0.42
CLOSE = 5  # pixels of the source; closes the hairline of white round a temple before a tower
CLOSE_NEAR = 9  # and the light lines drawn inside the near row's roofs, where they cross
SEAM = 16  # pixels of the mask at each end, eased to one profile: the strip repeats

# Windows: a grid of cells over the towers, one window in each, lit or dark by a hash of the
# cell. No random generator: the same picture gives the same file on every machine.
CELL_W, CELL_H = 5, 6  # pixels of the mask
WINDOW_W, WINDOW_H = 2, 3
LIT_OF_100 = 34  # cells in a hundred with their window lit
EDGE = 5  # pixels; windows keep this far inside a tower's outline
GROUND = 0.10  # share of the height at the bottom with no windows: the haze hides it anyway


def ramp(tone: np.ndarray, full: float, none: float) -> np.ndarray:
    """1 where `tone` is at or under `full`, 0 at or over `none`, even in between."""
    return np.clip((none - tone) / (none - full), 0.0, 1.0)


def as_image(mask: np.ndarray) -> Image.Image:
    return Image.fromarray(np.round(mask * 255.0).astype(np.uint8), "L")


def load() -> np.ndarray:
    """The band of the source the strip shows, as shares of white, top row first."""
    if not SOURCE.is_file():
        raise SystemExit(f"{SOURCE.relative_to(REPO)}: no such picture")
    tone = np.asarray(Image.open(SOURCE).convert("L"), dtype=np.float64) / 255.0
    height, width = tone.shape
    # The strip is TOP degrees high at the scale that makes the whole width ARC degrees.
    rows = round(width * TOP / ARC)
    if rows > height:
        raise SystemExit(
            f"{SOURCE.relative_to(REPO)}: {width} x {height} is too low for a strip of "
            f"{ARC:g} by {TOP:g} degrees, which needs {rows} rows"
        )
    band = tone[height - rows :, :]
    built = ramp(band, BUILT_FULL, BUILT_NONE)
    if built[: max(1, rows // 20), :].max() > 0.0:
        raise SystemExit(
            f"{SOURCE.relative_to(REPO)}: something reaches the top of the strip; the tallest "
            f"building must stay under {TOP:g} degrees"
        )
    if built[-1, :].min() < 1.0:
        raise SystemExit(f"{SOURCE.relative_to(REPO)}: the bottom row is not all ground")
    # Both ends must be the same bare ground, or the strip shows a step where it repeats.
    left = int(np.argmax(built[:, 0] > 0.5))
    right = int(np.argmax(built[:, -1] > 0.5))
    if abs(left - right) > 2:
        raise SystemExit(
            f"{SOURCE.relative_to(REPO)}: the two ends stand {abs(left - right)} rows apart"
        )
    return band


def masks(band: np.ndarray) -> tuple[Image.Image, Image.Image]:
    """The built mask and the near mask at the strip's size."""
    near = as_image(ramp(band, NEAR_FULL, NEAR_NONE))
    near = near.filter(ImageFilter.MaxFilter(CLOSE_NEAR)).filter(ImageFilter.MinFilter(CLOSE_NEAR))
    # The source also keeps a hairline of white round a temple that stands before a tower.
    built = as_image(ramp(band, BUILT_FULL, BUILT_NONE))
    built = built.filter(ImageFilter.MaxFilter(CLOSE)).filter(ImageFilter.MinFilter(CLOSE))
    size = (WIDTH, HEIGHT)
    near = near.resize(size, Image.Resampling.LANCZOS)
    built = built.resize(size, Image.Resampling.LANCZOS)
    near = meet(near)
    # What is near is built: the closed lines, and whatever the resampling rounded apart.
    built = Image.fromarray(np.maximum(np.asarray(meet(built)), np.asarray(near)), "L")
    return built, near


def meet(mask: Image.Image) -> Image.Image:
    """`mask` with its two ends eased to their mean over SEAM columns, so they are equal."""
    pixels = np.asarray(mask, dtype=np.float64).copy()
    mean = (pixels[:, 0] + pixels[:, -1]) / 2.0
    for i in range(SEAM):
        share = i / SEAM  # 0 at the edge column: all mean
        pixels[:, i] = mean + (pixels[:, i] - mean) * share
        pixels[:, -1 - i] = mean + (pixels[:, -1 - i] - mean) * share
    return Image.fromarray(np.round(pixels).astype(np.uint8), "L")


def windows(built: Image.Image, near: Image.Image) -> Image.Image:
    """Lit windows on the far row's towers: solid far wall, well inside its outline."""
    wall = (np.asarray(built) == 255) & (np.asarray(near) == 0)
    inside = np.asarray(
        Image.fromarray(wall.astype(np.uint8) * 255, "L").filter(
            ImageFilter.MinFilter(2 * EDGE + 1)
        )
    )
    lit = np.zeros((HEIGHT, WIDTH), dtype=np.uint8)
    last_row = HEIGHT - round(GROUND * HEIGHT)
    for top in range(0, last_row - CELL_H, CELL_H):
        for left in range(0, WIDTH - CELL_W, CELL_W):
            cell = (left // CELL_W) * 73856093 ^ (top // CELL_H) * 19349663
            if cell % 100 >= LIT_OF_100:
                continue
            y, x = top + 1, left + 1
            if inside[y : y + WINDOW_H, x : x + WINDOW_W].min() == 255:
                # Two brightnesses, by another bit of the hash.
                lit[y : y + WINDOW_H, x : x + WINDOW_W] = 255 if (cell >> 7) % 3 else 150
    return Image.fromarray(lit, "L")


def main() -> int:
    if len(sys.argv) != 1:
        print(__doc__)
        return 2
    built, near = masks(load())
    lit = windows(built, near)
    MASK.parent.mkdir(parents=True, exist_ok=True)
    Image.merge("RGB", (built, near, lit)).save(MASK, "BMP")
    check_bmp(MASK)
    share = [float((np.asarray(m) > 127).mean()) * 100.0 for m in (built, near, lit)]
    print(
        f"{MASK.relative_to(REPO)}: {WIDTH} x {HEIGHT}, {ARC:g} by {TOP:g} degrees, "
        f"built {share[0]:.1f}%, near {share[1]:.1f}%, windows {share[2]:.2f}%, "
        f"24 bpp, {MASK.stat().st_size} bytes"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
