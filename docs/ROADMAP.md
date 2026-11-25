# Roadmap

Master plan with rationale: `~/.claude/plans/i-think-it-is-kind-candy.md` (the only plan file).
Steps take about **7–10 min**: one idea, about 1–3 files, one screenshot; anything bigger gets
split first. Every step: debug build with zero warnings, ctest green, **one** `--shot` reviewed,
commit. At a stage end, or when a step touches the renderer or streaming, also the release
flyover (≥ 60 fps, p99 < 33 ms), checkpoint shots in `docs/checkpoints/`, and tag `stage-N`.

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
  250/1000/5000 m; whole-cell uploads cause 25 ms frames in the worst 1 %; value-noise
  contours and short texture repeats show as axis-aligned patterns: rotate or warp them.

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
  repeat made axis-aligned loops and lattices), terrain noises rotated per octave; `rock` view;
  lot-wide pad slabs replaced by a foundation skirt round each building, `hillside` view)
- [x] **5c** Ocean: a plane round the camera, normal-mapped waves, Fresnel + sky reflection, shore
  foam from depth. Files: `src/ocean.*`, `shaders/ocean.*`, renderer
  (quad from gl_VertexID; 20 sines with deep-water speeds + noise chop, faded by pixel
  footprint into roughness; scene depth copied (sample 0) to a texture, water thickness →
  red-first extinction, dual-source blending; rim foam + surf bands of equal depth. The camera
  pass is now reversed Z (`glClipControl` 0..1, `GL_GREATER`): with 0.1 m near, standard depth
  quantised the water thickness into stripes. Known: long swells still streak at grazing angles)

## Stage 6 — Neighbourhoods, roads, plots, fences
- [ ] **6a1** Neighbourhood sites: seeded centres on dry, gentle land; type, 15° frame angle,
  density. Files: new `src/neighbourhood.hpp/.cpp`, `tests/test_neighbourhood.cpp`
- [ ] **6a2** Region per tile (nearest centre) + greenbelt mask (borders, steep ground).
  Files: `src/neighbourhood.*`, overlay in `terrain::debugMap`
- [ ] **6a3** Zones from the neighbourhood type instead of radial rings; nothing on greenbelt.
  Files: `src/grid.hpp` (`zoneAt`), `src/gen/cell.cpp`
- [ ] **6b1** Road graph: ring arc round downtown ending near the shore, arterials between
  centres (straight-segment polylines); connectivity test, map overlay. Files: new `src/roads.*`
- [ ] **6b2** Local street grids in each neighbourhood frame, clipped to its region. Files: `src/roads.*`
- [ ] **6c1** Road ribbons draped on smoothed heights, clipped per cell. Files: new `src/gen/road_mesh.*`
- [ ] **6c2** Junction patches + lane markings. Files: `src/gen/road_mesh.*`, `shaders/bake_material.frag`
- [ ] **6c3** Sidewalks + kerbs. Files: `src/gen/road_mesh.*`
- [ ] **6d1** Plots from street blocks, each facing a street (pure + tests). Files: new `src/plots.*`
- [ ] **6d2** Buildings on plots facing their street, jitter on houses and barns; replaces
  `planCell`'s lot grid. Files: `src/gen/cell.*`
- [ ] **6e1** `fenceRun(polyline, style, lod)`: picket, board, chain-link. Files: new `src/gen/fence.*`
- [ ] **6e2** Iron, hedge, low brick wall; per-neighbourhood palettes, gates, gaps, leaning sections.
- [ ] **6e3** Panels stepping down slopes; LOD1 alpha strip.
- [ ] **6f1** Rural fields subdivided outside the neighbourhoods. Files: `src/plots.*`
- [ ] **6f2** Post-and-rail fences + dry-stone walls along fields and roads. Tag stage-6.

## Stage 7 — Vegetation
- [ ] **7a1** Instanced renderer: per-cell instance buffers, one mesh per kind and LOD.
- [ ] **7a2** Broadleaf tree generator with LOD meshes.
- [ ] **7a3** Live oak, palm, pine.
- [ ] **7b1** Bush and shrub generator.
- [ ] **7b2** Bushes in gardens and verges.
- [ ] **7c1** Greenbelt forest placement (near).
- [ ] **7c2** Cross billboards mid-range.
- [ ] **7c3** Canopy shell far away.
- [ ] **7d1** Street and garden trees.
- [ ] **7d2** Grass near the camera. Tag stage-7.

## Stage 8 — Memory + smoothness
- [ ] **8a** LOD dither fade.
- [ ] **8b** Packed ~24 B vertices.
- [ ] **8c** Index buffers.
- [ ] **8d** Uploads split across frames. Tag stage-8.

## Later (split into 7–10 min steps when reached)
9+ third person + Jolt, animation, cars, heli / rooftops, clouds, missions.
