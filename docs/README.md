# town: a procedural coastal island town

A seeded open world built from scratch, with no engine. It depicts a sunny US-coast town
in the Charleston, Savannah and Galveston mould, streamed in cells with LOD.
The street view matters most.

## Gameplay

The game is a third-person crime game with a first-person camera option. The player
explores on foot or by car, aircraft, boat or train, with traffic and pedestrians simulated
nearby. On foot the player can enter buildings, pick up weapons and fight.
Pedestrians who fall after being shot stay down while the area is active. The player
respawns after death and the camera snaps to the respawn point. Pedestrians
can still recover from other knockdowns.
New games start facing two equipment tables at the town square with seven
weapons. Each military base has a table by its gate with the rocket launcher,
flamethrower and minigun. Walk up to a weapon to pick it up.
The flamethrower reaches 18 m. People hit by the flames flee and eventually
collapse from the burns.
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
| [environment.md](environment.md) | The look, generation, roads, buildings |
| [rendering.md](rendering.md) | Renderer, streaming, trees and plants, sky and clouds |
| [performance.md](performance.md) | Flyby frame times and cell streaming measurements |
| [learnings.md](learnings.md) | Findings from the landscape and LOD overhaul |

Read the articles a task touches and update them in the same commit as the code. Keep them
short and free of step history. See [source locations](../CLAUDE.md#where-things-are)
in `CLAUDE.md`, alongside its commands and controls.

## Documentation practice
Keep goals and durable decisions here, pending work in the roadmap, technical implementation
details in the appropriate articles.  Use environment.md for visual direction and
inspection views. Refer to "Where things are" for the geometry and render passes code.

## Tech choices
- **Stack:** C++20, OpenGL 4.6 core (glad2), SDL3, GLM, ImGui, doctest, Jolt; MSYS2 Clang and
  Ninja. One precompiled header (`src/pch.hpp`: std, glm, Jolt) for our targets; Debug has
  line tables only (`-gline-tables-only`), Release is `-O2` (frames are GPU-bound); no C++
  module scan.
- **No assets:** our own hash noise; buildings, plants, cars, people and sounds are all code.
- **Small renderer:** forward PBR, not deferred.
- **Not until needed:** ECS, scene graph, editor, asset pipeline, splines.

## How we work
The user is new to graphics and Claude writes the code. Sessions are short, so we follow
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
  - one commit containing the change, its article update and the removal of its roadmap entry.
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
  - Keep detailed crowns close to the camera and simplify them with distance. See
    [tree detail ranges](rendering.md#per-model-detail).
  - Never cutting into buildings.
- **Play:**
  - A loose follow camera that orbits, swings behind the direction of travel and never
    overtakes the car.
  - Simple collision.
  - Smooth animation; upright people with calm arms.
  - Hit cars react, then carry on, unless they become very upset and hit chase the player..
- **Missions:**
  - A "crime atmosphere": about 75 runs in 5 colour series, found by driving about.
  - A compass and screen markers point the way.
  - A cartoonish giver talks at the camera like a TV reporter.
  - Taxi fares from "borrowed" taxis.
  - One percentage, and a trophy at 100 %.
- **City extras:** a highway viaduct over a street, in or near the city. A big window.
- **Working style:**
  - A plan followed step by step.
  - Short docs.
  - A free CPU.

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
  - See [levels of detail](rendering.md#levels-of-detail) for the distance ranges.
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
