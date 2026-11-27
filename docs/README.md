# Docs

Start with [intro.md](intro.md), then [ROADMAP.md](ROADMAP.md). Read an article when a task
touches it. Each article is the one place its subject is written down: change it in the same
commit as the code, and keep it short. File locations are in `CLAUDE.md`.

| File | What it covers |
|---|---|
| [intro.md](intro.md) | The project, the tech choices and how we work |
| [ROADMAP.md](ROADMAP.md) | Known issues and the next steps, nothing else |
| [environment.md](environment.md) | The look, generation (island, plan, plots, farms, tracks, cells), roads, buildings |
| [rendering.md](rendering.md) | Renderer, streaming, how the look is made, trees and plants, sky and clouds |
| [gameplay.md](gameplay.md) | Player, controls, camera, menu, physics, people, traffic and pedestrians |
| README.md (this file) | The index, what the user wants, the cross-cutting decisions |

## What the user wants

The user's asks and decisions, from the reviews after stages 3, 6, 7 and 9 and the review
rounds of steps 20–36. Check new work against this before showing it.

### Look
- **No visible grids:**
  - Streets curve, branch and end in cul-de-sacs.
  - Only downtown has a grid, and an irregular one.
  - Nothing lines up with the 256 m cells.
- **Houses:**
  - Modest, varied villas, placed unevenly: 1–3 storeys, 2–3 windows across (4 is rare).
  - Nothing wide or covering much ground, and no lot-wide slabs.
  - Sheds and garages in the yards.
- **Downtown:** human scale, with high-rises of 9–22 storeys on 18–34 m plots. Either
  buildings reach the street or the ground is paved. The plaza is a park, and more parks are
  welcome.
- **Neighbourhoods:** many, with many fenced plots. Every place needs a road or a dirt road
  to it.
- **Fields:** varied fences, but none round fields. Fields have crisp borders and rows up
  close.
- **Land:** mountains are slopes, not stairs. Trees are mixed and bushes too, not only pines.
- **Roads:** kerbs and sidewalks are liked and must join up. No floating discs, and no kerb
  rings in the middle of junctions.
- **Trees:**
  - Fuller crowns.
  - Leaf cards are liked; the textured see-through shells inside them stay.
  - Opaque lumps that read as balls from below are not wanted.
  - Detail as before out to about 120–150 m.
  - Crowns never cut into buildings.

### Play (asked before stage 10)
- **Follow camera:** loose, never fixed to the player.
  - It orbits, and swings behind the direction of travel after a moment.
  - It aims a little ahead of and above the player.
  - After standing still a while it re-centres gently.
  - It never overtakes a fast car.
- **Collision:** stays simple (jumping; steep hills stop you).
- **Animation:**
  - Switches states smoothly and leaves room for combat items.
  - People walk upright with calm arms and planted feet.
- **Cars:** hit cars react physically, then carry on where they were going. Cars drive arcade
  style: grippy and fast, and they stay on four wheels.

### Decisions taken
- **Trees:** baked leaf textures instead of per-pixel patterns (step 25: "roughly double fps").
- **Clouds:** marched at half resolution with a depth-aware composite (step 29: "option one").
- **Missions:** stay planned as stage 19 (see `ROADMAP.md`).

### Working style
- Short sessions and early results, YAGNI, few bugs.
- A plan followed step by step.
- Short docs: detail invites drifting into details, and the tests guard against regressions.
- No history in the docs: a finished step leaves the roadmap, and git keeps the rest. A few
  overarching articles rather than many small ones.
- Questions as numbered plain text, not dialogs.
- Keep the CPU free: the heavy debug suite runs only at stage ends.

## Decisions

Cross-cutting choices, and what looks odd in the code but is intended. Choices that belong to
one area sit in its article, under "On purpose".

### Key decisions
- **Determinism:**
  - Everything is seeded by `rng::hash(seed, …)`, never by load order or std distributions.
  - There is one `town::Plan` per seed (island, neighbourhoods, roads, plots, farm tracks),
    built once and shared read-only by the workers.
  - Generators are pure: `randomX(Rng&, …)` makes params, then
    `generateX(MeshBuilder&, params, lod)` builds the mesh.
- **World space:**
  - Positions are doubles; meshes are cell-local floats.
  - Rendering is camera-relative with reversed Z.
  - LOD rings are 250 / 1000 / 5000 m, and fog hides the far edge.
- **Tests over docs:** procedural code is pure and unit-tested, so its rules live in tests.
  The docs keep the why.
- **A new game rebuilds everything:** World, People and Play make one `Game` per seed
  (`main.cpp`). The renderer is re-made too: it drops every streamed cell and re-bakes in a
  second or two, rather than being taught to forget a world.
- **Physics and AI only near the player:** colliders exist in the 3×3 cells round the player,
  and traffic and pedestrians within a few hundred metres. The rest of the world is drawn,
  not simulated.

### On purpose
- **Cell seams:** whatever crosses a cell edge is owned by exactly one cell, decided from
  world coordinates (roads in 8 m pieces by their middle, forest on a jittered 8 m world grid).
  Each cell uses its own Rng stream, so neighbours meet exactly and LOD0 and LOD1 place
  things identically.
- **Built at the origin, then turned:** buildings face +z while built. Houses and barns then
  sit a few degrees askew.
- **LOD switches dither** (`lod_fade.glsl`) instead of popping: trees by distance, cells by
  time.
