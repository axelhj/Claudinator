# Decisions

Cross-cutting choices, and what looks odd in the code but is intended. Choices that belong to
one domain sit in that domain's article, under "On purpose".

## Key decisions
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

## On purpose
- **Cell seams:** whatever crosses a cell edge is owned by exactly one cell, decided from
  world coordinates (roads in 8 m pieces by their middle, forest on a jittered 8 m world grid).
  Each cell uses its own Rng stream, so neighbours meet exactly and LOD0 and LOD1 place
  things identically.
- **Built at the origin, then turned:** buildings face +z while built. Houses and barns then
  sit a few degrees askew.
- **LOD switches dither** (`lod_fade.glsl`) instead of popping: trees by distance, cells by
  time.
