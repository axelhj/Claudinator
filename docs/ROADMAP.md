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
- [x] **6a** Neighbourhoods (`src/neighbourhood.*`, `src/plan.*`): downtown on the origin, others
  on jittered candidates (dry, flat across ~100 m, 820 m apart), zone by distance (≤ 2 office,
  ≤ 2 industrial), 15° frames, noisy reach; regions = nearest centre within its reach;
  greenbelt = 22 m each side of every border, 60 m off the beach, slope > 0.14. Zones come from
  `Plan::zoneAt` (radial rings gone). `--map` overlay.
- [x] **6b** Roads (`src/roads.*`): street grid per neighbourhood (pitch and widths by zone,
  a block centred on the hood), nodes/streets kept where the region allows, largest connected
  piece only, no nodes within 75 m of the plaza; ring arc (radius 425 m) open to the beach with
  straight runs down to the shore, 3 spokes, MST arterials of two straight segments.
- [x] **6c** Road meshes (`src/gen/road_mesh.*`): 8 m ownership lattice per road (a cell owns the
  pieces whose middle it holds; coarser LODs merge them, so neighbours meet at any LOD); height =
  highest ground within 4 m + 0.12; junction squares, sidewalk corners and mouths, kerbs,
  skirts, round joints on polylines, yellow/white lines (LOD0). Ring/arterials sit 4-6 cm above
  streets where they overlap.
- [x] **6d** Plots (`src/plots.*`): house rows (20 m fronts) back to back, corner plots or a whole
  block elsewhere; all corners in the hood, off greenbelt, plaza and main roads. Buildings are
  generated with the street at +z and turned to the plot (houses/barns ±3.4° + shift).
- [x] **6e** Fences (`src/gen/fence.*`, `src/gen/yard.*`, `shaders/fence.glsl`): cut-out panels
  (`Material::Fence`, pattern + height in windowId, discarded in the PBR and shadow pass,
  dithered where finer than a pixel), posts, top rail + barbed wire, hedges/brick/dry-stone
  blocks, panels step down slopes, missing/leaning panels, LOD1 strip, none at LOD2.
  Yard palette per neighbourhood; each shared lot line drawn once (left side; the back only by
  the plot facing +z/+x); warehouses chain-link all round.
- [x] **6f** Countryside (`src/fields.*`, `src/gen/rural.*`): farms on a jittered 600 m grid,
  per-farm field grid (15° steps), crops as premultiplied terrain vertex colour (uv.y = weight),
  post-and-rail or dry-stone field edges (some open), post-and-rail along arterials, farmsteads.
  Known: crop borders are as coarse as the terrain grid (8/16/32 m staircase).
  Flyover (release): 207 fps avg, p99 12.6 ms.

## Stage 6R — Review fixes (after the stage 6 review, before stage 7)
User review of stage 6: no rectangular street grids (2×2 plots per block looked like a
chessboard; cells are a rendering aid, houses must not follow them); roads are neat but too
uniform; houses too wide and too many, too even; villas 1–3 storeys, 2–3 windows across (4 is
rare); sheds in yards; fields look odd and blurry up close; houses on slabs again; mountains
look like stairs.
- [x] **6R1** Terrain (`src/terrain.cpp`): terraces only in a few noisy cliff bands and with
  softer risers, so mountains read as slopes, not stairs.
- [x] **6R2** Streets (`src/roads.*`, `src/plan.cpp` map): `StreetGrid` gone; every street is a
  `Road` polyline. Downtown: an irregular grid (block pitch varies per row/column, slight
  bends). Other hoods: a curving collector through the centre, branches every 50–110 m that
  curve and end in cul-de-sacs or join another street; industrial gets long straight spurs.
- [x] **6R3** Street meshes (`src/gen/road_mesh.cpp`): polylines with sidewalks (cut where
  another road crosses), cul-de-sac bulbs, lift by road rank; grids code removed.
- [x] **6R4** Frontage plots (`src/plots.*`, `src/gen/yard.cpp`): plots walk along each street
  side with varied widths, depths, gaps and empty lots, set at the corridor's edge; no overlaps
  (back-to-back conflicts shrink or drop); shared side lines drawn once, ends fenced.
- [x] **6R5** Houses (`src/gen/victorian.cpp`, `src/gen/cell.*`): villas 1–3 storeys, 2–3
  windows wide (4 rare), smaller footprints with varied setbacks; pad and foundation from the
  building's own footprint (no lot-wide slab); fewer houses.
- [x] **6R6** Sheds (`src/gen/shed.cpp`): garden sheds and garages in back yards.
- [x] **6R7** Fields (`src/gen/field_mesh.*`, `shaders/`): crops as crisp field meshes draped
  exactly on the terrain triangles, a Crop material with rows along the field, grass margins
  between fields, more pasture; crop vertex colour on the terrain removed.
- [x] **6R8** Views, checkpoints, flyover, tag `stage-6r`. Flyover (release): 253 fps avg,
  p99 10.0 ms.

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
