# tools

The asset kit v0.2 generators, moved here from the original `42run-assets/` folder. They now write
directly into `../assets/`, and their renders go to `../docs/kit/`.

| Script                           | Output                                                   | Needs                     |
| -------------------------------- | -------------------------------------------------------- | ------------------------- |
| `kitgen.py` (+ `kit_concept.py`) | `assets/models/*.obj` (+ `palette.mtl`), `palette.png`, `kit.json` | numpy, pillow             |
| `chunks.py`                      | `assets/chunks.json`                                     | —                         |
| `png2bmp.py`                     | `assets/images/palette.bmp` (24-bit BI_RGB, what the engine's own loader reads) | pillow |
| `json2chunk.py`                  | `assets/chunks/*.chunk` from `chunks.json` + the three M2 cube chunks; `--check` validates | — |
| `json2kit.py`                    | `assets/kit.txt` (bounds + collider kind per asset) from `kit.json`; `--check` validates | — |
| `digits.py`                      | `assets/hud/digit_{0-9,m}.obj`, seven-segment HUD glyphs (M2.8) | — |
| `preview.py`                     | `docs/kit/preview_*.png` (quick software raster)         | numpy, pillow, matplotlib |
| `blender_check.py`               | mesh validation report                                   | `bpy` (Blender 5.2)       |
| `blender_render.py all`          | `docs/kit/blender_*.png` (the ground-truth look)         | `bpy`                     |

Python environment: `pyproject.toml` + `uv.lock` at the repo root, Python **3.13** (pinned in
`.python-version`, because the `bpy` wheels exist only for CPython 3.13). `uv` downloads that
interpreter itself and creates `.venv/` (gitignored).

```sh
uv sync                                   # numpy, pillow, matplotlib, ruff
uv sync --group blender                   # + bpy 5.2 (Blender as a module, ~400 MB)
uv run tools/kitgen.py && uv run tools/chunks.py
uv run tools/blender_check.py             # mesh validation in real Blender
uv run tools/blender_render.py all        # reference renders -> docs/kit/
uv run ruff format tools                  # formatter
uv run ruff check tools                   # linter (add --fix for safe autofixes)
uv run pyright                            # type checker (same engine as Pylance)
```

Pylance/pyright config is `[tool.pyright]` in `pyproject.toml`; the `fake-bpy-module-5.2` stubs give
it types for `bpy`, `bmesh` and `mathutils` without the 400 MB `bpy` install.

`bmesh` and `mathutils` come with `bpy` and become importable only after `import bpy`. Ruff's
isort config gives `bpy` its own section so it is always imported first.

Regenerating with a different numpy version may flip `0.0000` to `-0.0000` in some `vn` lines,
so the OBJ loader must accept negative zero. Meshes and palette pixels come out identical.

