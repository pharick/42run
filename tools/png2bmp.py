"""Convert a PNG to the 24-bit uncompressed BMP the engine's own loader reads (M1.7).

Why BMP: PNG needs inflate; the subject forbids image libraries in the game, and a 24-bit BMP
is a 54-byte header followed by bottom-up rows of BGR bytes, each row padded to 4 bytes.
Pillow writes exactly that layout (BITMAPINFOHEADER, BI_RGB) for an RGB image.

Run:  uv run tools/png2bmp.py                       # palette.png and emissive_light_mask.png -> assets/images/
      uv run tools/png2bmp.py in.png out.bmp        # any file
"""

from __future__ import annotations

import struct
import sys
from pathlib import Path

from PIL import Image

HERE = Path(__file__).resolve().parent
ASSETS = HERE.parent / "assets"


def convert(src: Path, dst: Path) -> tuple[int, int]:
    image = Image.open(src).convert("RGB")
    image.save(dst, "BMP")
    return image.size


def check(path: Path) -> None:
    """Assert the header is what src/engine/texture expects; fail loudly otherwise."""
    data = path.read_bytes()
    magic, _size, _r1, _r2, offset = struct.unpack_from("<2sIHHI", data, 0)
    header_size, width, height, planes, bpp, compression = struct.unpack_from("<IiiHHI", data, 14)
    if magic != b"BM":
        raise SystemExit(f"{path}: not a BMP (magic {magic!r})")
    if header_size != 40 or offset != 54:
        raise SystemExit(
            f"{path}: expected BITMAPINFOHEADER at 14 and pixels at 54, got {header_size}/{offset}"
        )
    if planes != 1 or bpp != 24 or compression != 0:
        raise SystemExit(
            f"{path}: expected 24 bpp BI_RGB, got planes={planes} bpp={bpp} compression={compression}"
        )
    if height <= 0:
        raise SystemExit(f"{path}: top-down BMP (negative height) is not supported by the loader")
    stride = (width * 3 + 3) & ~3
    if len(data) != offset + stride * height:
        raise SystemExit(f"{path}: size {len(data)} != 54 + {stride} * {height}")


def main(argv: list[str]) -> int:
    if len(argv) == 1:
        pairs = [
            (ASSETS / "palette.png", ASSETS / "images" / "palette.bmp"),
            (ASSETS / "emissive_light_mask.png", ASSETS / "images" / "emissive_light_mask.bmp"),
        ]
    elif len(argv) == 3:
        pairs = [(Path(argv[1]), Path(argv[2]))]
    else:
        print(__doc__)
        return 2
    for src, dst in pairs:
        dst.parent.mkdir(parents=True, exist_ok=True)
        width, height = convert(src, dst)
        check(dst)
        print(
            f"{src.name} -> {dst.relative_to(Path.cwd()) if dst.is_relative_to(Path.cwd()) else dst}: {width}x{height}, 24 bpp, {dst.stat().st_size} bytes"
        )
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
