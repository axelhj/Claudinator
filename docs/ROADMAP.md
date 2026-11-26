# Roadmap

The step list and its status. The why, the key decisions and what is **on purpose** are in
`docs/PLAN.md`; the file map is in `CLAUDE.md`; details of finished steps are in git history.
Steps take **under ~7 min**: one idea, about 1–3 files, one screenshot; anything bigger gets
split first. Every step: debug build with zero warnings, ctest green, **one** `--shot`
reviewed, commit. At a stage end, or when a step touches the renderer or streaming, also the
release flyover (≥ 60 fps, p99 < 33 ms), checkpoint shots in `docs/checkpoints/`, tag `stage-N`.

Status: [x] done, [ ] todo.

## Done
- **0** Build gate: presets, SDL3/GLM/ImGui, GL 4.6 debug context, camera, hot reload, `--shot`, doctest.
- **1** Lighting: PBR, 2 shadow cascades, Preetham sky, env cubemap + SH, baked material array.
- **2** Grid + streaming: workers, LOD rings + hysteresis, upload budget, culling, flyover benchmark.
- **3** Buildings: MeshBuilder, 10 window kinds, facades LOD0/1/2, office, high-rise, Victorian,
  barn, warehouse, showcase panel.
- **4** Interior mapping behind window glass, painted mullions on glass strips (`interior` view).
- **5** Island maps (`--map`), terrain meshes with skirts, sand/grass/rock blend, foundations,
  ocean (waves, Fresnel, depth foam), reversed Z, 5 km range.
- **6** Neighbourhoods (zones, 15° frames, greenbelts), ring road + spokes + MST arterials, road
  meshes (sidewalks, kerbs, markings), fences (8 styles, cut-out panels), farms and farmsteads.
  Flyover 207 fps, p99 12.6 ms. Tag `stage-6`.
- **6R** Review fixes: mountain terraces only in bands; grown streets (collector, branches,
  cul-de-sacs; downtown an irregular grid) replacing grids; plots along street frontage;
  smaller, fewer villas; pads from the building footprint; sheds and garages; crop fields
  draped on the terrain with a row material. Flyover 253 fps, p99 10.0 ms. Tag `stage-6r`.

Known issues: long ocean swells streak at grazing angles; asphalt looks dark navy in sun;
green crop rows read a bit like striped lawn (soil takes the crop tint); office
neighbourhoods grow few streets; some cliff bands still look stepped.

## Stage 7 — Polish before vegetation
User notes after 6R: tall buildings have had a faint dither for a while, showing per facade
direction (90° spans) — maybe weaker now, maybe a different issue; the ring road is a perfect
circle out in the green and should wind through built land; sidewalk kerbs don't join at bends
and corners (keep them, they make the scenes interesting — just join them).
- [x] **7a1** Reproduce the facade dither: views of one high-rise from 4 sides at 2 distances
  (`src/main.cpp`); say whether it is still visible and on which sides.
- [x] **7a2** Isolate it: debug toggles for shadows, painted mullions, interior mapping and LOD2
  painted windows (`shaders/pbr.frag`, `src/renderer.*`, overlay keys).
- [x] **7a3** Fix the cause found (likely shadow bias on sun-facing walls, or fine patterns
  faded by pixel footprint); before/after checkpoints from 4 sides.
- [x] **7b1** Ring road shape (`src/roads.cpp`, `tests/test_roads.cpp`): radius wanders with noise
  (about 330–650 m), bending in and out round the neighbourhoods; open to the beach, both ends
  running down to the shore.
- [x] **7b2** Built land along the ring (`src/neighbourhood.cpp`): downtown reaches past the
  ring, no greenbelt along it.
- [x] **7b3** Plots line the ring (`src/plots.cpp`): frontage on both sides where it runs
  through a neighbourhood, with a verge.
- [x] **7b4** Streets join the ring (`src/streets.cpp`, `src/roads.cpp`): street ends near it
  become shared ring vertices; spokes only where no street joins.
- [x] **7c1** Sidewalks join at bends (`src/gen/road_mesh.cpp`): each sidewalk strip's end is
  mitred on the bend's bisector (capped at 90°), so outside and inside meet exactly; `bend` view.
- [ ] **7c2** Sidewalk corners at junctions (`src/gen/road_mesh.cpp`): a rounded corner piece
  with a curved kerb between the two cut sidewalk ends.
- [ ] **7d** Release flyover, checkpoints, docs, tag `stage-7`.

## Stage 8 — Vegetation
- [ ] **8a1** Instanced renderer: per-cell instance buffers, one mesh per kind and LOD.
- [ ] **8a2** Broadleaf tree generator with LOD meshes.
- [ ] **8a3** Live oak, palm, pine.
- [ ] **8b1** Bush and shrub generator.
- [ ] **8b2** Bushes in gardens and verges.
- [ ] **8c1** Greenbelt forest placement (near).
- [ ] **8c2** Cross billboards mid-range.
- [ ] **8c3** Canopy shell far away.
- [ ] **8d1** Street and garden trees.
- [ ] **8d2** Grass near the camera. Tag `stage-8`.

## Stage 9 — Memory + smoothness
- [ ] **9a** LOD dither fade.
- [ ] **9b** Packed ~24 B vertices.
- [ ] **9c** Index buffers.
- [ ] **9d** Uploads split across frames. Tag `stage-9`.

## Later (split into steps under 7 min when reached)
10+ third person + Jolt (colliders near the player, character controller, orbit camera),
animation (CC0 glTF character, GPU skinning), cars, heli / rooftops, clouds, missions.
