# town: a procedural coastal island town

A seeded open world built from scratch, with no engine: a sunny US-coast island town
(Charleston / Savannah / Galveston feel), streamed in 256 m cells with LOD. On top of it is a
third-person crime game: walking, driving, traffic, pedestrians and shooting, with missions
next. The user is new to graphics and Claude writes the code. Sessions are short, so we follow
YAGNI, aim for early visible results and keep bugs few. The street view matters most.

| File | What it covers |
|---|---|
| [ROADMAP.md](ROADMAP.md) | Known issues and the next steps, nothing else |
| [environment.md](environment.md) | The look, generation, roads, buildings |
| [rendering.md](rendering.md) | Renderer, streaming, trees and plants, sky and clouds |
| [gameplay.md](gameplay.md) | Player, camera, physics, people, traffic and pedestrians |

Read the articles a task touches. Each is the one place its subject is written down: change
it in the same commit as the code and keep it short, with no step history. File locations,
commands and controls are in `CLAUDE.md`.

## Tech choices
- **Stack:** C++20, OpenGL 4.6 core (glad2), SDL3, GLM, ImGui, doctest, Jolt; MSYS2 Clang and
  Ninja. One precompiled header (`src/pch.hpp`: std, glm, Jolt) for our targets; Debug has
  line tables only (`-gline-tables-only`), Release is `-O2` (frames are GPU-bound); no C++
  module scan.
- **No assets:** our own hash noise; buildings, plants, cars, people and sounds are all code.
- **Small renderer:** forward PBR, not deferred.
- **Not until needed:** ECS, scene graph, editor, asset pipeline, splines.

## How we work
- **Steps of at least about 11 min:** one area of work each; split only what is much bigger.
  Questions to the user go as numbered plain text, never the question dialog.
- **Batches:** work through the planned steps in order without asking; the user gives
  feedback after the last one.
- **Playtest points:** group the user's loose points by area into numbered steps with
  lettered parts in ROADMAP (quick fixes first), then implement them without asking.
- **Rough roadmap items** the user adds: review them, ask about problems, and plan them
  into lettered steps at the start or end of a batch; never skip them.
- **Token thrift:** grep, then read only the line ranges needed; skip a shot when the
  tests confirm the change.
- **Every step:**
  - a release build with zero warnings;
  - the release tests (about 20 s);
  - **one** `--shot` reviewed;
  - its roadmap entry deleted, its article updated, and a commit.
- **Renderer or streaming steps, and stage ends:**
  - a release flyover (≥ 60 fps and p99 < 33 ms on the GTX 1650);
  - the debug suite (UBSan, about 260 s on every core, so never per step);
  - a checkpoint shot.

## What the user wants
Check new work against this before showing it.
- **No visible grids:**
  - Streets curve, branch and end in cul-de-sacs.
  - Only town centres have a grid feel (downtown and the small centres), loose and
    irregular.
  - Nothing lines up with the cells.
- **Houses:**
  - Modest, varied, unevenly placed: 1–3 storeys, 2–3 windows across.
  - Sheds and garages in the yards.
- **Downtown:** human scale (9–22 storeys at most), with low-rise patches and suburbs round
  it. Buildings reach the street, or the ground is paved. There are parks.
- **Neighbourhoods:**
  - Many fenced plots, and a square with a civic building.
  - One or two small offices or workshops each.
  - A road or a dirt road to every place.
- **Land:**
  - Crisp fields with no fences round them.
  - Slopes, not stairs.
  - Lush, mixed forest, not uniform rings.
- **Roads:** kerbs and sidewalks join up. No floating discs, and no kerb rings in
  junctions.
- **Ground:** grass and bare ground keep a visible texture out to 100 m.
- **Play:** few markers at once; the map shows where things are. Crashes and cars should
  feel physical (handbrake turns, locking brakes, roll-overs, wrecks that burn).
- **Trees:**
  - Full crowns of leaf cards round see-through shells, with no opaque balls.
  - Detail out to about 120–150 m.
  - Never cutting into buildings.
- **Play:**
  - A loose follow camera that orbits, swings behind the direction of travel and never
    overtakes the car.
  - Simple collision.
  - Smooth animation; upright people with calm arms.
  - Arcade cars that stay on four wheels.
  - Hit cars react, then carry on.
- **Missions:**
  - A crime atmosphere: about 75 runs in 5 colour series, found by driving about.
  - No titles: a compass and screen markers point the way.
  - A cartoonish giver talks at the camera like a TV reporter.
  - Taxi fares from stolen taxis.
  - One percentage, and a trophy at 100 %.
- **City extras:** a highway viaduct over a street, in or near the city. A big window.
- **Working style:**
  - A plan followed step by step.
  - Short docs.
  - A free CPU.

## Decisions
- **Determinism:**
  - Everything is seeded by `rng::hash(seed, …)`, never by load order or std distributions.
  - There is one read-only `town::Plan` per seed, shared by the workers.
  - Generators are pure: `randomX(Rng&, …)` makes params, then
    `generateX(MeshBuilder&, params, lod)` builds the mesh.
- **Tests over docs:** the rules of procedural code live in its tests; the docs keep the why.
- **World space:**
  - Positions are doubles; meshes are cell-local floats.
  - Rendering is camera-relative with reversed Z.
  - LOD rings are 250 / 1000 / 5000 m.
- **Simulated only near the player:** colliders, traffic and pedestrians live in the cells
  round the player. The rest of the world is drawn, not simulated.
- **A new game rebuilds everything**, the renderer too, rather than teaching it to forget a
  world.
- **Cell seams:** whatever crosses a cell edge is owned by one cell, decided from world
  coordinates, with its own Rng stream. Neighbours meet exactly, and the LODs place things
  identically.
- **User choices:**
  - Baked leaf textures (about double the fps near trees).
  - Clouds at half resolution.
