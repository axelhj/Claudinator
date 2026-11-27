# town: a procedural coastal island town

A seeded open world built from scratch, with no engine: a sunny US-coast island town
(Charleston / Savannah / Galveston feel). It has a glass downtown behind a beach, pastel
Victorian streets, industry and barns inland, and hills and a ridge. The world streams in
256 m cells with LOD. On top of it is a third-person game: walking, driving, traffic,
pedestrians and shooting. Missions are next.

The user is new to graphics and Claude writes the code. Sessions are short, so we follow
YAGNI, aim for early visible results and keep bugs few. The player is mostly on the ground,
so what the street shows matters most.

## Tech choices (original, still in force)
- **Language and build:** C++20, MSYS2 Clang + Ninja, CMake presets.
- **Graphics:** OpenGL 4.6 core through glad2, with SDL3 for the window and input.
- **Libraries:** GLM for maths, ImGui for menus and panels, doctest for tests, Jolt for physics
  (added at stage 11).
- **No assets:** noise is our own hash noise (bit-exact, no dependency). Buildings, plants,
  cars and people are all code.
- **Small renderer:** forward PBR rather than deferred (see [rendering.md](rendering.md)).
- **Not until needed:** ECS, scene graph, deferred renderer, editor, asset pipeline, splines.

## How we work
- **Steps under about 7 min:** one idea, about 1–3 files; split anything bigger first.
  Several steps per request are fine when asked. Questions to the user go as numbered plain
  text.
- **Every step:**
  - a release build with zero warnings (`-Wall -Wextra -Werror`);
  - the release tests (about 20 s), or the touched areas with `-tc=`;
  - **one** `--shot` reviewed;
  - a `ROADMAP.md` line, the domain article updated, and a commit.
- **Stage end, or a step touching the renderer or streaming:**
  - the debug build and the full debug suite (UBSan and assertions, about 260 s with every
    core busy, so not per step);
  - a release flyover (≥ 60 fps and p99 < 33 ms on the GTX 1650);
  - checkpoint shots in `docs/checkpoints/`;
  - a `stage-N` tag.
- **Code rules:** in `CLAUDE.md` (files under 400 lines, pure and tested procedural code,
  `rng::hash` only, CRLF).
- **Numbering:** stages 0–18 were planned as stages and split into lettered steps. From 20 on,
  work came as review fixes numbered as single steps (20–36). Stage 19, Missions, was planned
  early and is still ahead.
