"""What the tools share: where the repository's directories and the kit's two tables are, how to
read them, the obstacle contexts and the number spelling of the text formats.

Every path is absolute, so a tool runs from any directory. Nothing here imports another tool.
"""

from __future__ import annotations

import json
from pathlib import Path
from typing import Any

TOOLS = Path(__file__).resolve().parent
REPO = TOOLS.parent
ASSETS = REPO / "assets"
# Local output, not checked in: /build/ is ignored. The renders used to live in docs/kit/.
RENDERS = REPO / "build" / "renders"
KIT_JSON = ASSETS / "kit.json"  # written by kitgen.py
KIT_TXT = ASSETS / "kit.txt"  # written by json2kit.py from kit.json

# Where a spawnable obstacle may appear (M3.6): any chunk, or only indoor / outdoor ones.
CONTEXTS = ("any", "indoor", "outdoor")


def num(v: float) -> str:
    """Shortest exact-enough spelling: 1 -> '1', 1.5 -> '1.5', -11.4 -> '-11.4'."""
    f = float(v)
    return str(int(f)) if f == int(f) else repr(round(f, 4))


def read_kit_json() -> dict[str, Any]:
    """The whole of kit.json, parsed."""
    return json.loads(KIT_JSON.read_text())


def kit_asset_names() -> set[str]:
    """The names of the meshes on disk, one per OBJ file in assets/models."""
    return {p.stem for p in (ASSETS / "models").glob("*.obj")}
