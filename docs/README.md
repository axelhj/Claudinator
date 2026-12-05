# town: a procedural coastal island town

A seeded open world built from scratch, with no engine. It depicts a coastal country
in an american mould. It uses streamed in cells at multiple LOD:s.

## Gameplay

The game is a third-person crime game with a first-person camera option. The player
explores on foot or by car, aircraft, boat or train, with traffic and pedestrians simulated
nearby. On foot the player can enter buildings, pick up weapons and fight.
Pedestrians who fall after being shot stay down while the area is active. The player
respawns after death. Pedestrians can recover after lighter knockdowns.
At 100 km/h, tapping a steering key makes a small correction. Holding it
for about half a second gives the car the steering range for a swerve.
Use S to brake while moving forward and Space for the rear handbrake.
E exits moving vehicles, including aircraft in flight. Hold Shift with the
helicopter cyclic to fly loops and rolls. I skips night to morning after
checking if the current car needs to be flipped. Indoors, the camera moves
to first person and restores the selected view on leaving.
Gunfire can deflate exposed aircraft tyres. A blue triangle on the minimap
points to the nearest military airport gate.
Each seed has 75 missions in five series, including timed checkpoint runs, deliveries
and taxi fares. The game tracks completion per seed and awards a trophy at 100%.

## Documentation

| File | What it covers |
|---|---|
| [ROADMAP.md](ROADMAP.md) | Known issues and the next steps, nothing else |

Read the articles a task touches and update them in the same commit as the code. Keep them
short and free of step history. See [source locations](../CLAUDE.md#where-things-are)
in `CLAUDE.md`, alongside its commands and controls.

## Tech choices
- **Stack:** C++20, OpenGL 4.6 core (glad2), SDL3, GLM, ImGui, doctest, Jolt; MSYS2 Clang and
  Ninja. One precompiled header (`src/pch.hpp`: std, glm, Jolt) for our targets; Debug has
  line tables only (`-gline-tables-only`), Release is `-O2` (frames are GPU-bound); no C++
  module scan.
- **No assets:** our own hash noise; buildings, plants, cars, people and sounds are all code.
- **Small renderer:** forward PBR, not deferred.
- **Not until needed:** ECS, scene graph, editor, asset pipeline, splines.

## The agents role
You're architect, engineer and artist of this landscape simulator-driven game. Make plans and build
them independently (or mostly). Use the reference images well. The procedural generation and rendering
speed are paramount. Carefully interpret user prompts.

## How we work
The user is new to graphics and the agent writes the code. Sessions are short, so we follow
YAGNI, aim for early visible results and keep bugs few.

- **Steps size:** one area of work each; for a large step, suggest a split into substeps
  when planning.
  Questions to the user go as numbered plain text, never the question dialog.
- **Playtest points:** group the user's loose points by area into numbered steps with
  lettered parts in ROADMAP (quick fixes first).
- **Token thrift:** grep and read only needed line ranges.
- **Every numbered step or lettered substep:**
  - a release build with zero warnings;
  - the release tests (about 20 s);
  - one commit containing the change, its article update and the removal of its roadmap entry. The commit subject includes the step number.
- **Screenshots:** Review one `--shot` for changes that need a visual check. Tests suffice
  when they fully verify the change. For renderer or streaming steps and at stage ends,
  always review a shot and save it under `docs/checkpoints/`.
- **Renderer or streaming steps, and stage ends also require:**
  - a Release street-level run using the [performance targets](../CLAUDE.md#how-we-work);
  - the debug suite (UBSan, about 260 s on every core).

## What the user wants
Check new work against this before showing it.
- **Generally no visible grids or grid-like patterns:**
  - Streets curve, branch and end in cul-de-sacs.
  - Only town centres have a grid feel (downtown and the small centres), loose and
    irregular.
  - Nothing obviously aligns with the cells edges.
  - Environments are dense and detailed; variation, colors, beauty and near-infinite blended variation are more important than rendering techniques, polygon count and realistic lighting.
- **Houses:**
  - Varied, unevenly and realistically (resembling real life city layouts) placed: 1–3 storeys, 2–3 windows across all the way to many-story scrapers and industrial estates, farms and anything in between.
  - Sheds and garages in the yards.
- **Nature:**
  - The game world features realistic and beautiful nature that is streamed in with minimal visible stream-ins.

## Environment

Seeded, deterministic generation runs without GL and is unit-tested.
`--map out.png` writes three maps for the region selected by `--region N` (default 0).
`out.png` shows about 16 km across the town, `out-region.png` shows about 32 km,
and `out-world.png` covers the selected region's full bounds.

## Direction

- **Coast.** A sunny coastal town in a southern US mould. Varied and with palms by the shore.
- **Downtown.** Glass towers, stone art-deco scrapers and brick blocks behind a gentle beach, with slab paving and parks.
- **Residential.** Pastel clapboard villas with contrasting trim, bay
  windows, porches and shingle roofs. Houses, sheds and barns have painted
  corner boards and close-up eave and gable trim.
- **Inland.** Warehouses give way to barns, crops, pasture and dirt tracks.
  Mixed broadleaf, live oak and pine forest covers hills and ridges.

## Decisions

- **Determinism:**
  - Everything is seeded by `rng::hash(seed, …)`, never by load order or std distributions.
  - The active region has a read-only `town::Plan` shared by the workers.
  - Generators are pure: `randomX(Rng&, …)` makes params, then
    `generateX(MeshBuilder&, params, lod)` builds the mesh.
- **Tests over docs:** the rules of procedural code live in its tests; the docs keep the why.
- **World space:**
  - Positions are doubles; meshes are cell-local floats.
  - Rendering is camera-relative with reversed Z.
- **Simulated only near the player:** colliders, traffic and pedestrians live in the cells
  round the player. The rest of the world is drawn, not simulated.
- **Cell seams:** whatever crosses a cell edge is owned by one cell, decided from world
  coordinates, with its own Rng stream. Neighbours meet exactly, and the LODs place things
  identically.
- **Performance:** The engine starts rendering the world in the fashion that each subregion of
  the map needs only to generate a single city or borough for large cities without planning out
  the entire map. Sparse highway-network nodes, major bridges, train-stops and airport locations
  are the only areas planned up front.
