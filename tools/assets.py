"""Run every asset generator in order, or check that the tree already holds what they write.

The generators, in the order they depend on each other: kitgen.py (meshes, palette, mask,
kit.json), json2kit.py (kit.txt), png2bmp.py (the two BMPs), json2chunk.py (the chunks and the
test fixtures), fontgen.py (the interface font), portraits.py (the portrait atlas), skyline.py
(the skyline mask). Everything
under assets/ and tests/fixtures/chunks/ is theirs except the hand-written files named in
HAND_WRITTEN.

A file counts as changed when its bytes differ, or for an image when its pixels differ: Pillow
does not write the same PNG bytes twice, so an image that only changed its encoding is put back
as it was. A file a generator did not write at all is an orphan: no tool makes it any more.

Run:  uv run tools/assets.py            # regenerate, list what changed (make assets)
      uv run tools/assets.py --check    # the same, then put the tree back; exit 1 on any change
"""

from __future__ import annotations

import io
import subprocess
import sys
from dataclasses import dataclass, field
from pathlib import Path

import numpy as np
from PIL import Image

from common import ASSETS, REPO, TOOLS

STEPS = (
    "kitgen.py",
    "json2kit.py",
    "png2bmp.py",
    "json2chunk.py",
    "fontgen.py",
    "portraits.py",
    "skyline.py",
)
ROOTS = (ASSETS, REPO / "tests" / "fixtures" / "chunks")
# Written by hand, relative to assets/: the generators' sources and what no tool makes.
HAND_WRITTEN = ("README.md", "chunks.json", "tuning.txt", "story.txt", "fonts/OFL.txt", "shaders/")
IMAGES = (".png", ".bmp")


@dataclass
class Report:
    """What one run of the generators did to the tree."""

    changed: list[str] = field(default_factory=list)  # one line each: the path and how
    new: list[Path] = field(default_factory=list)
    orphans: list[Path] = field(default_factory=list)

    def clean(self) -> bool:
        return not (self.changed or self.new or self.orphans)


def name(path: Path) -> str:
    """The path as the diagnostics print it: relative to the repository, forward slashes."""
    return path.relative_to(REPO).as_posix()


def hand_written(path: Path) -> bool:
    if not path.is_relative_to(ASSETS):
        return False
    relative = path.relative_to(ASSETS).as_posix()
    return any(relative == entry or relative.startswith(entry) for entry in HAND_WRITTEN)


def generated_files() -> list[Path]:
    """Every file the generators own, hidden files left out."""
    found: list[Path] = []
    for root in ROOTS:
        for path in sorted(root.rglob("*")):
            hidden = any(part.startswith(".") for part in path.relative_to(root).parts)
            if path.is_file() and not hidden and not hand_written(path):
                found.append(path)
    return found


def differing_pixels(old: bytes, new: bytes) -> int:
    """How many pixels differ; every pixel when the sizes do."""
    a = Image.open(io.BytesIO(old)).convert("RGBA")
    b = Image.open(io.BytesIO(new)).convert("RGBA")
    if a.size != b.size:
        return max(a.width * a.height, b.width * b.height)
    return int(np.any(np.asarray(a) != np.asarray(b), axis=-1).sum())


def first_difference(old: bytes, new: bytes) -> str:
    """How two text files differ: how many lines, and the first of them, cut short."""
    old_lines = old.decode(errors="replace").splitlines()
    new_lines = new.decode(errors="replace").splitlines()
    pairs = list(zip(old_lines, new_lines, strict=False))
    differing = [number for number, (a, b) in enumerate(pairs, start=1) if a != b]
    if not differing:
        return f"{len(old_lines)} lines became {len(new_lines)}"
    was, now = pairs[differing[0] - 1]
    count = len(differing) + abs(len(old_lines) - len(new_lines))
    return f"{count} lines differ, first line {differing[0]}: was '{was[:60]}', is '{now[:60]}'"


def run_steps(quiet: bool) -> bool:
    """Runs the generators; returns False as soon as one fails, after printing its output."""
    for step in STEPS:
        result = subprocess.run(
            [sys.executable, str(TOOLS / step)], capture_output=quiet, text=True, check=False
        )
        if result.returncode != 0:
            if quiet:
                sys.stderr.write(result.stdout + result.stderr)
            print(f"tools/{step}: failed with exit code {result.returncode}", file=sys.stderr)
            return False
    return True


def compare(before: dict[Path, bytes], stamps: dict[Path, int]) -> Report:
    """Compares the tree with `before`; puts back an image whose pixels did not change."""
    report = Report()
    for path in generated_files():
        if path not in before:
            report.new.append(path)
            continue
        if path.stat().st_mtime_ns == stamps[path]:
            report.orphans.append(path)
            continue
        old, new = before[path], path.read_bytes()
        if old == new:
            continue
        if path.suffix in IMAGES:
            pixels = differing_pixels(old, new)
            if pixels == 0:
                path.write_bytes(old)  # only the encoding changed
            else:
                report.changed.append(f"{name(path)}: {pixels} pixels differ")
        else:
            report.changed.append(f"{name(path)}: {first_difference(old, new)}")
    return report


def restore(before: dict[Path, bytes]) -> None:
    """Puts the tree back as it was before the generators ran."""
    for path in generated_files():
        if path not in before:
            path.unlink()
    for path, data in before.items():
        if not path.exists() or path.read_bytes() != data:
            path.write_bytes(data)


def main() -> int:
    arguments = sys.argv[1:]
    if arguments not in ([], ["--check"]):
        print("usage: assets.py [--check]", file=sys.stderr)
        return 2
    check = arguments == ["--check"]

    files = generated_files()
    before = {path: path.read_bytes() for path in files}
    stamps = {path: path.stat().st_mtime_ns for path in files}
    if not run_steps(quiet=check):
        if check:
            restore(before)
        return 1
    report = compare(before, stamps)
    if check:
        restore(before)

    for line in report.changed:
        print(line)
    for path in report.new:
        print(f"{name(path)}: new file")
    for path in report.orphans:
        print(f"{name(path)}: no generator writes it; delete it or name it in HAND_WRITTEN")
    if report.clean():
        print(f"{len(files)} generated files, all up to date")
        return 0
    count = len(report.changed) + len(report.new) + len(report.orphans)
    if check:
        print(f"{count} of {len(files)} generated files are stale: run `make assets`")
        return 1
    print(f"{count} of {len(files)} generated files changed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
