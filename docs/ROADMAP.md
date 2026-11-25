# Roadmap

Full plan with rationale: `~/.claude/plans/opus-i-m-on-windows-twinkly-dolphin.md` (v1) and
`~/.claude/plans/i-think-it-is-kind-candy.md` (v2: island, terrain, neighbourhoods, roads, fences,
vegetation). Steps take about **14–21 min** each; anything bigger gets split. Every step: debug
build green with zero warnings, tests pass, `--shot` screenshot reviewed, release flyover
≥ 60 fps with p99 < 33 ms, commit. Tag at each stage end.

Key decisions: 8 m tiles, 256 m cells (32×32 tiles), 64×64 cells world; generators are
`randomize(Rng&)` → `generate(Params, Lod)`, seeded by `hash(seed, cellX, cellZ, idx)`.
v2: the world is an island of blended landscapes (plain, hills, mountains); downtown sits
behind a beach; lots and streets live in rotated neighbourhood frames (15° steps) with
greenbelts between them; roads are straight-segment polylines; fences follow plot edges.

Status: [x] done, [ ] todo.

## Done (details: `CLAUDE.md` file map, git history)
- **0** Build gate: presets, SDL3/GLM/ImGui, GL 4.6 debug context, camera, hot reload, `--shot`, doctest.
- **1** Lighting: PBR, 2 shadow cascades, Preetham sky, env cubemap + SH, baked material array.
- **2** Grid + streaming: workers, LOD rings + hysteresis, upload budget, culling, flyover benchmark.
- **3** Buildings: MeshBuilder, 10 window kinds, facades LOD0/1/2, office, high-rise, Victorian,
  barn, warehouse, zone placement, showcase panel.
- Lessons: a built-up LOD0 cell is 30–50 MB (52 B vertices, no indices), so rings are
  250/1000/5000 m; whole-cell uploads cause 25 ms frames in the worst 1 %.

## Stage 4 — Facades up close
- [x] **4a** Interior mapping (rooms behind the glass from windowId) + mullion relief on flat glass
  strips. Files: `shaders/window.glsl`, `shaders/pbr.frag`
  (room box traced from the glass in metres via exact uv derivatives; floor/ceiling/walls,
  one furniture plane, lamps or ceiling panels when lit; curtain walls get spandrel bands;
  windowId bit 30 = `kWindowStrip`, strip rooms span 3.5–7 m or the whole floor; painted
  aluminium/bronze mullions with a rounded normal + groove; `interior` view)

## Stage 5 — Island terrain + sea
- [x] **5a** World maps: island mask, landscape regions, blended height, ridge + cliffs, a beach
  stretch with the town centre behind it. Files: `src/noise.hpp`, `src/terrain.hpp/.cpp`,
  `tests/test_terrain.cpp`, `--map` in main
  (own hash-based gradient noise instead of FastNoiseLite: bit-exact, no dependency; the town
  stays at the origin and the island slides so its coast is 600 m away; debug map is a 1024²
  PNG via `--map PATH`, not the `top` view, which only sees ~4 km)
- [x] **5b** Terrain mesh per cell and LOD (skirts), beach/grass/rock blend, real `groundHeight`,
  building pads + foundation skirts. Range retune (LOD2 to ~3 km, denser fog).
  Files: `src/gen/terrain_mesh.*`, `src/gen/cell.*`, `shaders/terrain.glsl`, `Island::ground`
  (33/17/9 heights per cell side, skirts 3/10/30 m; deep-sea cells skip terrain; uv.x carries
  the 4 m slope so far cliffs keep rock; `Island::ground` levels the plaza; pads = lot grown to
  whole tiles at the highest corner + concrete sides, no lot below 1.8 m or dropping > 4 m;
  views are heights above the ground; `grid::groundHeight` removed, the walk camera reads the
  island; `beach` and `cliffs` views. Follow-up: range back to 5 km, fog 5.5e-4;
  rock threshold wanders with noise (coarse LODs cut patches along their triangles), rock
  cracks on Voronoi plate edges + a second rock scale (value-noise contours and the 6 m
  repeat made axis-aligned loops and lattices), terrain noises rotated per octave; `rock` view)
- [x] **5c** Ocean: a plane round the camera, normal-mapped waves, Fresnel + sky reflection, shore
  foam from depth. Files: `src/ocean.*`, `shaders/ocean.*`, renderer
  (quad from gl_VertexID; 20 sines with deep-water speeds + noise chop, faded by pixel
  footprint into roughness; scene depth copied (sample 0) to a texture, water thickness →
  red-first extinction, dual-source blending; rim foam + surf bands of equal depth. The camera
  pass is now reversed Z (`glClipControl` 0..1, `GL_GREATER`): with 0.1 m near, standard depth
  quantised the water thickness into stripes. Known: long swells still streak at grazing angles)

## Stage 6 — Neighbourhoods, roads, plots, fences
- [ ] **6a** Neighbourhoods: seeded centres → regions on land, type, frame angle, density;
  greenbelt between them and on steep ground.
- [ ] **6b** Road graph: ring arc round downtown, arterials between centres, local grids clipped to regions.
- [ ] **6c** Road meshes draped on smoothed heights, junction patches, markings, sidewalks.
- [ ] **6d** Plots from street blocks; buildings face their street, jitter on houses and barns.
  Replaces `planCell`'s lot grid.
- [ ] **6e** Fences: `fenceRun(polyline, style, lod)`, per-neighbourhood palettes, gates, steps on slopes.
- [ ] **6f** Rural fields with post-and-rail fences and dry-stone walls.

## Stage 7 — Vegetation
- [ ] **7a** Instanced renderer + tree generator (broadleaf, live oak, palm, pine), LOD meshes.
- [ ] **7b** Bushes and shrubs (gardens, verges, greenbelt understorey).
- [ ] **7c** Greenbelt forests and scrub: near / billboard / canopy-shell levels.
- [ ] **7d** Street and garden trees, grass near the camera.

## Stage 8 — Memory + smoothness
- [ ] LOD dither fade, packed vertices (~24 B) + indices, uploads split across frames.

## Later
9+ third person + Jolt, animation, cars, heli / rooftops, clouds, missions.
