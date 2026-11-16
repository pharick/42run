#!/usr/bin/env python3
"""
42run modular asset kit generator: the entry script.

Builds the kit from the five piece modules, in the order that fixes the order of kit.json's
assets, and exports it. The palette, the Mesh class, the primitives and the registry are
kit_core.py's; the assets are kit_base.py's, kit_concept.py's, kit_campus.py's, kit_runner.py's
and kit_kitten.py's. Edit the numbers there, re-run, re-export.

Run:  uv run tools/kitgen.py       -> writes assets/models/*.obj (+ palette.mtl), assets/palette.png,
                                      assets/emissive_light_mask.png, assets/kit.json

kit.json is generated, never edited by hand: an asset's spawn data (`context`, M3.6)
and its point light (`light`, M3.7c) live on its register(...) call. tools/json2kit.py turns kit.json into the kit.txt the game reads.
"""

import json
import re
from typing import Any

from common import ASSETS, KIT_JSON
from kit_base import build_base_kit
from kit_campus import build_campus_kit
from kit_concept import build_concept_kit
from kit_core import (
    BLENDED_MATERIAL,
    EMISSIVE,
    KIT,
    OPACITY,
    PALETTE,
    PALETTE_COLS,
    PALETTE_ROWS,
    swatch_uv,
    write_emissive_light_mask,
    write_palette,
)
from kit_kitten import build_kitten_kit
from kit_runner import build_runner_kit


def build_kit():
    """Registers every asset. The order is the order of kit.json's assets: do not change it."""
    build_base_kit()  # v0.1: architecture, lab props, the first obstacles, the coin
    build_concept_kit()  # v0.2: pieces from the concept board
    build_campus_kit()  # M3.9-M3.11: pieces from the campus photos
    build_runner_kit()  # M4.13: the runner v3, from the concept sheet's character
    build_kitten_kit()  # M4.16: the kitten v2, from the concept sheet's companion


# --------------------------------------------------------------------------- export
def export():
    models = ASSETS / "models"
    models.mkdir(parents=True, exist_ok=True)
    build_kit()
    write_palette(ASSETS / "palette.png")
    write_emissive_light_mask(ASSETS / "emissive_light_mask.png")
    # The .mtl sits next to the meshes (OBJ resolves mtllib relative to itself); the PNG stays
    # at the asset root for the game, hence the ../ in map_Kd.
    with open(models / "palette.mtl", "w") as f:
        f.write("newmtl palette\nKa 1 1 1\nKd 1 1 1\nKs 0 0 0\nmap_Kd ../palette.png\n")
        # The blended faces of a mesh: the same texture, dissolved for Blender's preview. The
        # game takes the opacity from the mask, not from `d`.
        f.write(
            f"\nnewmtl {BLENDED_MATERIAL}\nKa 1 1 1\nKd 1 1 1\nKs 0 0 0\n"
            f"d {max(OPACITY.values()):g}\nmap_Kd ../palette.png\n"
        )
    manifest: dict[str, Any] = dict(
        units="metres",
        up="Y",
        forward="-Z",
        lanes=[-2.0, 0.0, 2.0],
        lane_width=2.0,
        chunk_length=12.0,
        wall_height=3.0,
        palette=dict(
            file="palette.png",
            emissive_light_mask="emissive_light_mask.png",
            emissive=sorted(EMISSIVE),
            opacity=dict(sorted(OPACITY.items())),
            blended_material=BLENDED_MATERIAL,
            cols=PALETTE_COLS,
            rows=PALETTE_ROWS,
            swatches={
                k: dict(col=c, row=r, rgb=rgb, uv=swatch_uv(k))
                for k, (c, r, rgb) in PALETTE.items()
            },
        ),
        assets={},
    )
    for name, a in KIT.items():
        nv, nf = a["mesh"].write_obj(models / (name + ".obj"), name)
        size = [round(b - a_, 3) for a_, b in zip(a["bounds_min"], a["bounds_max"], strict=True)]
        entry: dict[str, Any] = dict(
            file="models/" + name + ".obj",
            category=a["category"],
            verts=nv,
            tris=nf,
            size=size,
            bounds_min=a["bounds_min"],
            bounds_max=a["bounds_max"],
            collider=a["collider"],
        )
        if a["context"] is not None:  # a spawnable obstacle (M3.6); json2kit.py reads it
            entry["context"] = a["context"]
        if a["envelope"] is not None:  # a piece of a room's shell (M4.10); json2chunk.py reads it
            entry["envelope"] = dict(part=a["envelope"]["part"], open=float(a["envelope"]["open"]))
        if a["light"] is not None:  # a point light (M3.7c); json2kit.py reads it too
            entry["light"] = dict(
                offset=[float(v) for v in a["light"]["offset"]],
                color=[float(v) for v in a["light"]["color"]],
                radius=float(a["light"]["radius"]),
            )
        entry.update(attach=a["attach"], instanced=a["instanced"], notes=a["notes"])
        manifest["assets"][name] = entry
        print(f"{name:14s} {a['category']:13s} {nv:4d} v {nf:4d} tris  size {size}")
    with open(KIT_JSON, "w") as f:
        f.write(dump_json(manifest) + "\n")
    return manifest


def dump_json(data: Any) -> str:
    """json.dumps with indent 2, but a list of scalars stays on one line: `[-2.0, 0.0, 2.0]`."""
    text = json.dumps(data, indent=2)
    scalar = r"-?[0-9.eE+-]+|true|false|null|\"[^\"\n]*\""
    flat = re.compile(r"\[\n\s+((?:(?:" + scalar + r"),\n\s+)*(?:" + scalar + r"))\n\s+\]")
    return flat.sub(lambda m: "[" + re.sub(r",\n\s+", ", ", m.group(1)) + "]", text)


if __name__ == "__main__":
    export()
