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
- **7** Polish: facade speckle traced (high-rise views from 4 sides, `--off` debug switches) to
  unfiltered painted mullions, now box-filtered by pixel footprint (slats too); ring road
  wanders 330–650 m and bends in near other neighbourhoods, downtown reaches past it, plots
  line it, street ends run on to it (spokes only where none do); sidewalks mitred at bends,
  rounded kerb corners at junctions. Flyover 226 fps, p99 11.2 ms. Tag `stage-7`.
- **7e** Review fixes: downtown at half the scale (high-rises 9–22 storeys, plots 18–34 m); no
  fences round field edges; neighbourhoods 600 m apart (27 on seed 42, was 10). Flyover 224
  fps, p99 10.8 ms. Tag `stage-7e`.
- **8** Vegetation: instanced plants (per-cell instance buffers, one mesh per model and LOD,
  groups per 64 m chunk, mesh LOD by camera distance); broadleaf, live oak, palm, pine;
  round bushes, azaleas, palmettos; cut-out foliage cards; gardens, verges, street and
  back-yard trees; forest on greenbelts and wild land; baked impostor billboards past 120 m,
  a canopy shell in LOD2 cells; grass tufts within 45 m. Flyover 154 fps, p99 26.4 ms (shadow
  maps of leaf cards dominate). Tag `stage-8`.

Known issues: long ocean swells streak at grazing angles; asphalt looks dark navy in sun;
green crop rows read a bit like striped lawn (soil takes the crop tint); office
neighbourhoods grow few streets; some cliff bands still look stepped; distant glass towers
still show some per-pane noise from interior variety (no longer from mullions); leaf-card shadows are the flyover's worst
frames near the plaza; the canopy shell reads as smooth lumps from low angles.

## Stage 9 — Memory + smoothness
- [x] **9a** LOD dither fade: trees fade mesh <-> billboard per instance over 110-130 m (shadows
  36-44 m), bushes fade out there; a cell changing LOD dithers old -> new mesh over 0.6 s (plant
  sets too at LOD 1 <-> 2). Flyover 142 fps, p99 25.0 ms (was 137 / 27.0), max 45 ms (was 121).
- [x] **9b** Packed 32 B vertices (was 52): oct normal + material in one uint, R11G11B10 float
  tint; uv stays float (metres to ±374, too far for halves, so not 24 B). Packed on the workers.
  Flyover resident 194 -> 120 MB, 146 fps, p99 24.6 ms.
- [x] **9c** Index buffers: `pack::indexed` merges equal packed vertices (hash table on the
  worker), uint32 indices after the vertices in one buffer per mesh (plants too). A LOD0 cell
  21 -> 15 MB. Flyover resident 120 -> 80 MB, 154 fps, p99 24.1 ms.
- [ ] **9d** Uploads split across frames. Tag `stage-9`.

## Later (split into steps under 7 min when reached)
10+ third person + Jolt (colliders near the player, character controller, orbit camera),
animation (CC0 glTF character, GPU skinning), cars, heli / rooftops, clouds, missions.
