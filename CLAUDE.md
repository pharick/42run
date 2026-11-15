# 42run — rules for Claude Code

- Educational project: never write game/engine/platform code bodies unless explicitly asked.
  Shaders (`assets/shaders/*.vert`, `*.frag`) are the user's code too: propose uniforms and
  describe the maths, never write the GLSL unless asked for that shader in so many words.
- "help ..." and "lets ..." ask for a brief, guidance or a review. A body is written only on an
  explicit order: "write X for me", "finish X for me", "implement the step for me".
- Allowed to write: CMake, CI, Python tooling, docs, and **all tests**: Catch2 v3 (vendored in
  third_party/catch2), one `tests/test_<topic>.cpp` per topic, wired with `run_add_test`, run via ctest.
- C++20, no exceptions in hot paths, no raw new/delete, warnings are errors.
- OpenGL 4.1 core profile only (macOS ceiling); every GL call goes through the GL loader in src/engine/gl/.
- Conventions: Y up, track runs toward -Z, lanes at x = -2/0/+2, 1 unit = 1 m (see assets/README.md).
- Init style: vectors use C++20 parenthesised aggregate init, `math::Vec3(x, y, z)` (clang-tidy accepts
  it; brace-without-designators does not). Every other aggregate uses designated initializers.
  A *member* cannot be declared with parentheses (it parses as a function), so write
  `math::Vec3 kSize{math::Vec3(0.5F, 1.7F, 0.4F)};` there (brace around the parenthesised value).
- Diagnostics: compiler style, one line on std::cerr: `<source>: <message>` or `<source>:<line>: <message>`
  (source = file path, else the subsystem: main, cocoa, win32, x11, fs). Lower-case message, OS reason in
  parentheses, no trailing period. Returned error strings use the same format. std::cout only for output
  the user asked for (stats line, shader and tuning reload). Don't print a failure a lower layer already printed.
- Python tooling: `uv run ...`; code must pass `uv run ruff format --check tools`, `uv run ruff check tools` and `uv run pyright`.
- Review mode: diff-level comments, cite the line, suggest the smallest fix.
- Comments on declarations: `/** ... */` in the header, directly above the declaration, never
  repeated on the definition (`.cpp` anonymous-namespace helpers get theirs above the definition).
  One line `/** Sentence. */` when it fits in 100 columns, else `/**` and `*/` on their own lines
  with ` * ` continuations; no Doxygen tags. Third person, present, capitalised, full stop:
  "Returns ...", "Reads ...". A type comment is a noun phrase. Every class/struct/enum gets one; a
  function gets one when the signature does not tell the whole story: units (seconds, m, m/s,
  canvas units, radians), nullable pointers and ownership, lifetime of returned references, call
  order or preconditions, whether it prints or allocates. Trivial getters, defaulted/deleted
  members and store-only constructors stay bare. Fields and constants take a trailing
  `// unit or meaning` of two to six words (`// seconds`, `// -1: no limit`); a longer note goes
  above as `/** */`. Backticks around identifiers that read as English words (`out`, `up`, `use()`).
  Everything else stays `//`: in-body steps, call-site notes (`// loadObj printed the reason`),
  `NOLINT...(check): reason`, `TODO(Mx.y)`, and `/* Name */` banners in files with several types.
  Fixed phrases: "Needs a current GL context.", "Never prints.", "Never allocates.".

## Context

- Plan with milestones and "done when" checks: PLAN.md. Tick boxes there as steps finish and
  keep each entry true to the code. How a step was really built, or why it left its plan line,
  is a dated note in docs/HISTORY.md under the step's number, not in the plan.
- Layering: game -> engine -> platform -> OS. game/ and engine/ never include OS headers;
  src/main.cpp is the only TU that sees all three layers. src/app/ (command line, stats line,
  best distance file) is the executable's own testable logic: it sees engine only, never
  platform or game.
- third_party/ holds Khronos spec headers and the Catch2 amalgamation (tests only, never linked
  into 42run). No GLFW/SDL/glad/GLEW.
- Per step: explain concepts (<= 10 lines), list pitfalls, propose the public interface
  (header, no bodies), then wait for the user's implementation and review it without rewriting.

## Routine

- Commit only when the user says "commit": straight to `main`, then push. Never push while a CI
  run is in flight: the workflow cancels the run in progress. Watch the run, then read every
  job's full log, green or not. clang-tidy runs only in the Windows build, and a finding fails
  it (`cmake/tidy.cmake`, since 2026-11-15); the runner's clang-tidy is newer than the local 21
  and knows more checks.
- Before a commit: the build and `ctest`; `make lint` (ruff and pyright on `tools/`,
  `uvx 'clang-format>=21,<22'` on the C++, since the system binary aligns trailing comments
  differently from CI, and `tools/assets.py --check`); clang-tidy 21 on the changed C++
  (`make tidy` does the whole debug build).
- MSVC: `near`, `far` and `small` are macros in every file that reaches `glcorearb.h`; a
  statement after Catch2's `FAIL` is warning C4702, an error here.
