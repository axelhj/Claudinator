# town — procedural coastal town (C++20 / OpenGL 4.6, no engine)

Read first: `docs/PLAN.md` (why, key decisions, what the user wants, what is **on purpose**) and
`docs/ROADMAP.md` (the only step list; says which files each step touches). Keep both current.

## Rules
- Never read `third_party/` or `build/` (incl. `build/*/_deps/`). They're generated/vendored.
- Files stay under 400 lines. Pure generators (no GL) for all procedural code.
- Zero warnings: our target builds with `-Wall -Wextra -Werror`.
- Commit after each step; tag `stage-N` at stage end.

## Commands (Git Bash; toolchain is MSYS2 Clang 21 + Ninja in `C:\msys64\mingw64\bin`)
```
cmake --preset debug   && cmake --build --preset debug     # build/debug/town.exe
cmake --preset release && cmake --build --preset release   # build/release/town.exe
```
```
ctest --preset debug                                       # doctest unit tests (town_tests.exe)
./build/debug/town.exe --seed 42 --view default --shot docs/checkpoints/<step>.png   # waits for streaming idle; then Read the PNG
./build/debug/town.exe --view top --lod-tint --shot out.png   # LOD rings from above (red 0, green 1, blue 2)
./build/debug/town.exe --frames 120                        # smoke run; GL errors abort (exit 3)
./build/debug/town.exe --seed 42 --map out.png             # island + plan map (town::debugMap), no window
./build/release/town.exe --flyover --shot out.png          # perf run: prints frame stats, shoots end pose
./build/debug/town.exe --building office --bseed 3 --view building --shot out.png  # one building, plaza west
./build/debug/town.exe --building highrise --bseed 2 --view hr-south-far --off mullions --shot out.png  # debug: feature off
```
Controls: left-click scene = capture mouse to look (Esc frees, Esc again quits) or hold RMB;
WASD, Q/E down/up, Shift fast, wheel = fly speed, Tab fly/walk, F5 reload shaders.

## File map
- `CMakeLists.txt` — fetches SDL3 3.2.30, GLM 1.0.3, ImGui 1.92.9; vendored glad/stb/doctest; `townlib` (pure code, tested), `town` exe, `town_tests`. `town_options()` = -Werror + Debug UBSan trap + `_GLIBCXX_ASSERTIONS`. Shader dir is baked in as `TOWN_SHADER_DIR` (source tree, for hot reload).
- `CMakePresets.json` — debug/release configure, build and test presets (clang, Ninja)
- `third_party/` — glad2 2.0.8 (GL 4.6 core), stb_image_write 1.19, doctest 2.5.2
- `src/main.cpp` — args (`--seed --view --shot --map --frames --lod-tint --off --flyover --building --bseed --blod`), window/context (debug flag in Debug only), input, overlay (cell + draw stats, LOD tint, debug switches), loop (World update → renderer upload/evict + `stream`, 4 MB/frame budget; shots and the flyover wait for `renderer.busy()`), Optimus export
- `src/views.hpp` — named views `kViews` (default, closeup, materials, windows*, building*, interior, facade, downtown, suburb, plants, plants-back, plants-close, bushes, garden, industry, farms, beach, cliffs, hillside, field, rock, streets, hr-{north,east,south,west}[-far] (a showcase high-rise from 4 sides), bend, ring, aerial, top; zone views are placed for seed 42; heights are above the ground, `placeView`)
- `src/flyover.hpp` — flyover benchmark (`Fly` states, path above the plaza, `FlyoverReport`: frame
  times + GPU ms per render section, mean and p99)
- `src/gpu_timer.hpp` — `GpuTimer<N>`: GL timestamp queries per section (`begin`, `mark`), read 4 frames late
- `src/cull.hpp` — `cull::Aabb`, `bounds(vertices)`, `frustum(viewProj)` (Gribb–Hartmann planes), `visible` (pure; works for perspective and ortho)
- `src/gl.hpp/.cpp` — RAII handles (`gl::Buffer/VertexArray/Program/Texture/Framebuffer`), debug callback (aborts on errors, mutes known NVIDIA noise), `compileProgram`, `saveScreenshot`, `writePng`
- `src/shader_src.hpp/.cpp` — `#include` expansion with `#line` markers (pure). Errors print `[source i=file]`; NVIDIA reports `i(line)`
- `src/camera.hpp` — fly/walk camera (pure); walk mode reads `ground` (an `Island`); `proj` is reversed Z (0..1, near → 1)
- `src/rng.hpp` — `rng::hash(seed, ints...)` (order-sensitive) and `Rng` (SplitMix64: `next`,
  `below`, `range` inclusive, `uniform`, `chance`, `pick`). Never use std distributions (not portable)
- `src/noise.hpp` — `noise::gradient/fbm/ridged` (pure, doubles; gradients from `rng::hash` + 8-direction table, bit-exact)
- `src/terrain.hpp/.cpp` — `terrain::Island(seed)` (pure): noisy-disc coast (`shore` = signed m), soft-Voronoi
  landscapes (Plain/Hills/Mountains; plain site on the origin = town), ridge + terraced cliffs, per-landscape
  shore ramp (gentle beach vs cliff), shelf + sea floor; `sample/height`; `ground` = height with the
  plaza levelled (`kPadRadius`); island slid so the coast is
  `kBeachInland` 600 m from the origin along `beachDir`. `debugMap(island, size)` RGB for `--map`
- `src/grid.hpp` — `grid::` 8 m tiles, 32-tile (256 m) cells, 64×64-cell world centred on the
  origin (doubles); `TileCoord/CellCoord`, floor-div conversions, `Zone` enum, `kTownCentre`
- `src/neighbourhood.hpp/.cpp` — `town::Neighbourhood` (zone, 15° frame `u/v`, reach, density),
  `placeNeighbourhoods` (downtown = index 0), `Region{hood, edge, green}`, `hoodAt` (cheap) /
  `regionAt` (+ steep), `slopeAt`; `ringRadius(island, hoods, deg)` / `ringDegrees` (the ring's
  shape; downtown's reach = ring + `kPastRing`)
- `src/roads.hpp/.cpp` — every road a `Road` polyline (kind Ring/Arterial/Collector/Street, width,
  sidewalk, hood, deadEnd; roads[0] = ring), `RoadNet`, `buildRoads` (wandering ring, street ends
  run on to it as shared ring vertices, spokes where none join, MST arterials ending on street
  vertices), `segments`, `distanceToMainRoad`, `segmentCross`, `closestOnSegment/segmentDistance`
- `src/streets.cpp` — `buildStreets`: downtown irregular grid inside the ring (uneven pitch, jittered
  nodes, largest piece); other hoods grow a curving collector + wandering branches (cul-de-sac or join; junctions
  are shared vertices)
- `src/plots.hpp/.cpp` — `Plot{centre, front, size, hood, zone, seed, shared}`, `buildPlots`: frontage
  plots walked along each street side and the ring (behind a verge, zone of the land at each plot) (zone widths/depths/gaps/empty lots), clear of corridors and
  earlier plots (spatial hash + SAT)
- `src/fields.hpp/.cpp` — `Farm` (site, field grid, stone), `farm/farmAt`, `Crop`, `cropOf/cropColour`
- `src/plan.hpp/.cpp` — `town::Plan(seed)`: island + hoods + roads + plots (+ per-cell plot
  index `plotsIn`), `region/zoneAt/farmland/farmAt`; `town::debugMap` = terrain map + overlay.
  Built once in `World`; tests build one per seed and pass it to `planCell/generateCell`
- `src/shadow.hpp` — sun shadow cascades (pure): 2 cascades split at 30/180 m, sphere-fit + texel-snapped
  ortho, 2048² each. `shadow::kSunDir` must match `kSunDir` in `common.glsl`
- `src/sh.hpp` — SH9 (pure): `cubeDir` (GL cube-face convention), project cubemap texels, cosine
  convolve (result = irradiance/π), evaluate
- `src/sky.hpp/.cpp` — bakes `bake_sky.frag` into a 128² RGBA16F cubemap (box-filtered mips = blur),
  reads back mip 2 → `sh::` irradiance. Rebaked on F5
- `src/material_id.hpp` — `enum class Material` (pure; = texture array layer, order matches
  `bake_material.frag`; Ground = terrain, blended with the Sand and Rock layers; Fence = cut-out
  panels, Hedge; Leaves = cut-out foliage cards, Bark, Impostor = tree billboards), `kMaterialTile` = 2 m per texture repeat
- `src/materials.hpp/.cpp` — bakes `bake_material.frag` into two 512² mipmapped arrays:
  albedo (sRGB rgb + roughness a), detail (normal xy, AO, metallic). Rebaked on F5
- `src/mesh.hpp/.cpp` — `MeshBuilder` (pure; carries `surface` + `windowId`): tri/quad/box, and in a
  `Frame` (wall axes; uv = frame xy so walls tile seamlessly): face, polygon, block, insetFrame,
  archedInset; gable/hip roofs, cylinder, cone, trimBand; `footprintWalls`, `repeatAlong`
- `src/vertex_pack.hpp/.cpp` — `PackedVertex` (32 B GPU format: pos, uv floats; oct normal 2×12 bits + material << 24; R11G11B10F tint; windowId), `pack::vertices` (workers pack cells; renderer packs test scene/showcase, instancing the plant models; `setPackedVertexFormat` in instancing.cpp), `pack::Mesh` + `pack::indexed` (merges equal packed vertices, uint32 indices; one GL buffer per mesh: vertices then indices), `pack::unpack` for tests
- `src/scene.hpp/.cpp` — `Vertex` (what generators build: pos, normal, uv in metres, tint, material id, windowId), `Surface`,
  `addQuad`/`addBox`, `buildTestScene()` (pure): brick 8 m cube, concrete 2 m box, material panel +
  sphere row at z 14/16.5 (sits in the empty plaza; ground comes from cells)
- `src/workers.hpp` — `Workers` jthread pool; runs the queued job nearest `setFocus` first; `cancel(key)`
- `src/world.hpp/.cpp` — owns the `town::Plan` (island inside); `world::chooseLod` (rings 250/1000/5000 m to the cell's nearest point,
  64 m hysteresis on coarsening), `World::update(cameraXZ, budget)` → `Changes{uploads, evictions}`,
  `idle()`, `stats()`. Pure; meshes generated on workers, uploaded nearest-first within budget
- `src/gen/cell.hpp/.cpp` — `gen::planCell(plan, cell)` → `Placement{type, lot (centred, street
  at +z), centre, forward, seed, base, footing, plot}`: one per plot in the cell (zone `Mix` = build
  chance + type weights, Rng from `Plot::seed`) + farmsteads; `generateCell(plan, cell, lod)` =
  terrain + fields + roads + rural fences + buildings (built at +z, foundation skirt, turned
  to `forward`) + yard fences; sheds in house yards; offices/warehouses take a front part of the
  plot (`buildingLot`). Pads: ground sampled ≤ 8 m apart under the turned `footprint`; below
  `kMinPadGround` or dropping > `kMaxPadDrop` stays empty. Overloads taking a seed build a Plan
- `src/gen/road_mesh.hpp/.cpp` — `addRoads(out, plan, cell, lod)`, `roadHeight`: strips cut into 8 m
  pieces, sidewalks (`sidewalkRuns`) mitred at bends, cul-de-sac bulbs, markings
- `src/gen/road_parts.hpp` — internal to the road files: `Ctx`, `Near`, surfaces, `liftOf`, `sidewalkRuns`
- `src/gen/road_corner.cpp` — `addCorners`: rounded sidewalk + kerb corners at junction vertices
- `src/gen/fence.hpp/.cpp` — `FenceStyle`, `FenceSpec`, `fenceId`, `fenceRun(m, pts, spec, ground, lod)`
- `src/gen/yard.hpp/.cpp` — `addPlotFences` (per-hood palettes, gates, shared lines once)
- `src/gen/rural.hpp/.cpp` — `farmsteadsIn`, `addRuralFences` (arterial sides only; field edges stay open)
- `src/gen/field_mesh.hpp/.cpp` — `addFields`: non-pasture fields inset `kFieldMargin`, clipped to and
  draped exactly on the terrain triangles of the LOD, `Material::Crop` rows
- `src/gen/shed.cpp` — garden shed / garage (`BuildingType::Shed`), placed at the back of house yards
- `src/gen/terrain_mesh.hpp/.cpp` — `addTerrain(out, island, cell, lod)`: 32/16/8 quads per side of
  `Island::ground`, edge skirts 3/10/30 m, uv.x = 4 m slope (rock hint); cells deeper than 30 m skipped
- `src/gen/windows.hpp/.cpp` — `WindowKind` (10 kinds), `WindowSpec`, `defaultWindow/randomWindow`,
  `windowId(seed, Glass)` (bit 31 = LOD2 painted facade, 30 = `kWindowStrip`, 28..29 glass class), `openingIn`,
  `addWindowModule(m, frame, cell, spec, wall, id, lod)` (LOD0 full; LOD1 glass quad only)
- `src/gen/windows_compound.cpp` — `addBay`, `addDormer`, `buildWindowShowcase` (in the test scene)
- `src/gen/facade.hpp/.cpp` — `FacadeSpec` (floors, bay, A/B rhythm, ground/top/door), `windowAt`,
  `buildFacade(m, wall, spec, face, lod)` (curtain/ribbon upper floors as per-storey strips,
  `detailFloors`; LOD1 flat wall + glass, LOD2 painted via `paintedFacadeId`), `buildFacadeShowcase` (plaza east, `facade` view)
- `src/gen/building.hpp/.cpp` — `BuildingType`, `Footprint`, per-type `XParams` + `randomX(Rng&, lot,
  front, seed)` + `generateX(m, params, lod)`, `BuildingParams` (all five) + `randomBuilding`,
  dispatch `generateBuilding(m, type, seed, lot, front, lod)` / `(m, params, lod)`, shared parts (`frontBox`, `facadeAround`, `wallWithOpenings`, `flatRoof`, `hvacUnit`), `kShowcaseLot`
- `src/gen/office.cpp` — office (curtain / ribbon / punched), parapet, penthouse, HVAC, canopy
- `src/gen/highrise.cpp` — podium + setback tiers + crown (`Crown`), detail only near the street
- `src/gen/victorian.cpp` — house: sash + bay windows, porch, dormers, turret, pastel siding
- `src/gen/barn.cpp` — barn-house: gambrel/gable, sliding doors, loft door, cupola
- `src/gen/warehouse.cpp` — corrugated hall, dock doors, office annex, skylights
- `src/gen/plants.hpp/.cpp` — `Model` (11 trees, 7 bushes, 2 grass tufts), `plantMesh(m, lod)` (tree LOD1 =
  billboard: side quad turned to the viewer + level top quad, `Material::Impostor`), `impostorFrame`,
  `castsShadow`, `kPlantNear` 120 m / `kGrassFar` 45 m, `Plant` → `packPlants` → `Instances` (32 B
  `Instance`, groups of one model per 64 m chunk), `plantShowcase` (plaza, `plants` view)
- `src/gen/plant_parts.hpp/.cpp` — `gen::plant::` `Pattern` (card cut-out kind = windowId bits 0..3, seed
  bits 8..27), `Brush`, `tube`, `blob`, `leafCards`, `addCrown` (shaded mass + cards at LOD0)
- `src/gen/tree.hpp/.cpp` — `broadleafTree`, `liveOak` (limbs + Spanish moss), `palmTree`, `pineTree`
- `src/gen/bush.hpp/.cpp` — `roundBush`, `azalea` (blossoms), `palmetto` (fans), `grassTuft`; LOD0 only
- `src/gen/vegetation.hpp/.cpp` — `plantCell(plan, cell, lod)` (worker): forest + street trees
  (sidewalk pits, front yards, ring verges) + back-yard trees; LOD0 adds garden bushes, verge
  clumps and grass; none at LOD2
- `src/gen/forest.hpp/.cpp` — `forestDensity`, `addForest` (jittered 8 m world grid, square owned
  by its cell, species by coast / height / noise, understorey), `addCanopy` (LOD2 shell mesh in the cell)
- `src/gen/grass.hpp/.cpp` — `addGrass`: 1.28 m jittered grid on the LOD0 terrain triangles, 4 m masks
- `src/showcase.hpp/.cpp` — `Showcase`: ImGui panel for the showcase lot (show, type, seed + reroll,
  LOD, main params per type); main pushes `mesh()` to `Renderer::setShowcase` on change
- `src/instancing.hpp/.cpp` — `Instancing` (GL): one buffer per model × LOD, one instance buffer per
  cell; per group LOD by distance to the camera (groups straddling a switch draw both, dithered per instance; LOD 1 <-> 2 sets fade in/out over `kLodFadeSeconds`), grass skipped past `kGrassFar`, shadow pass skips
  `!castsShadow` and draws trees as billboards past `kShadowNear` (40 m); `drawModel` for bakes
- `src/impostors.hpp/.cpp` — `Impostors::bake`: side + top view of each tree's LOD0 mesh into 256²
  premultiplied albedo + view-space normal arrays (`bake_impostor.frag`); rebaked on F5
- `src/cell_meshes.hpp/.cpp` — `GpuMesh` (one buffer: vertices then indices), `makeGpuMesh`; `CellMeshes`: upload queue written ≤ budget bytes per frame (`stream`), complete meshes swapped in, old LOD kept as `leaving` for the fade, plants handed to `Instancing` at the swap
- `src/renderer.hpp/.cpp` — `uploadCell/evictCell/stream` (→ `CellMeshes`), test scene + showcase, shared VAO,
  local AABB per mesh; each pass culls against its own frustum (camera, or cascade ortho box) and
  fills `Renderer::Stats` (meshes/triangles per pass). `setDebugOff` (`kNoShadows/Mullions/Interior/Painted` → `uDebugOff`).
  A cell changing LOD keeps its old mesh (`CellMeshes::leaving`) for 0.6 s, dithered against the new one; `busy()` holds shots.
  Camera-relative: render origin = camera's cell origin (xz), `uOffset` per mesh from doubles.
  Shadow pass (depth array, one FBO per layer) → 4× MSAA RGBA16F target:
  sky pass → PBR geometry → ocean → tonemap to window (camera pass in reversed Z, GL_GREATER). Test
  scene + showcase sit at the plaza height. Texture units: 1 shadow, 2 env, 3 albedo, 4 detail, 5 scene depth, 6/7 impostor albedo/normal
- `src/ocean.hpp/.cpp` — `Ocean`: copies the MSAA depth (sample 0) to a texture, draws the sea quad with
  dual-source blending (final = colour + (1 − opacity) · scene)
- `shaders/` — `foliage.glsl` (leaf / frond / moss / fan / blade card cut-outs from windowId, dithered
  to coverage when finer than a pixel; `foliageShadowKeep` = cheap one-blob-per-cell version for
  the shadow pass), `impostor.glsl` (billboard sampling, un-premultiply, top quad faded by view
  angle), `bake_impostor.frag`; `terrain.glsl` (Ground: grass / crops / dune / dry + wet sand / triplanar rock by height, slope,
  world noise via `uRenderOrigin`), `fence.glsl` (cut-out fence patterns, used by pbr.frag and
  shadow.frag; shadow.vert passes uv/material/windowId), `ocean.vert/.frag` (sine + noise waves faded by footprint, Fresnel env
  reflection + sun glint, extinction by water thickness, rim + surf foam, fog), `window.glsl` (per-window glass look from windowId: interior-mapped room behind
  the glass, blinds, lights; LOD2 `paintedWindow`; strips (bit 30) get painted mullions in pbr.frag), `common.glsl` (sun, Preetham sky `skyRadiance()`, ground, fog, exposure; tune + F5),
  `pbr.vert/.frag` (GGX + Lambert, 3×3 bilinear PCF with normal offset + cascade blend,
  SH ambient, env cubemap with lod = roughness·6, normal maps via cotangent frame, height fog),
  `shadow.vert/.frag` (depth only), `fullscreen.vert`, `sky.frag` (sky + sun disc),
  `bake_sky.frag`, `bake_material.frag` (tileable procedural materials, height → normal),
  `tonemap.frag` (per-sample ACES, sRGB, dither)
- `tests/` — `test_main.cpp` (doctest main), `test_camera.cpp`, `test_shader_src.cpp`, `test_shadow.cpp`, `test_sh.cpp`, `test_rng.cpp`, `test_grid.cpp`, `test_world.cpp` (LOD rings, order-independent cell hashes, threaded settle + move/evict), `test_cull.cpp`,
  `test_mesh.cpp` + `mesh_checks.hpp` (valid / closed / volume / outward checks), `test_gen.cpp`,
  `test_cell.cpp` (plans in the cell / apart / off the plaza, zone type shares, MB budget per LOD),
  `test_terrain.cpp` (determinism, coast closes, town behind a gentle beach, mountains + cliffs, continuity),
  `test_terrain_mesh.cpp` (level plaza, shared edges, deep sea empty, pads on dry gentle ground),
  `test_neighbourhood.cpp` (sites, regions, farms), `test_roads.cpp` (grids, ring, connectivity),
  `test_road_mesh.cpp` (above ground, same area at LOD0/1), `test_vertex.cpp` (small floats, oct normals, packed cells round-trip, indexed = same triangles), `test_plants.cpp` (packing, meshes on
  the origin, gardens off buildings, forest off roads/beach, grass on LOD0 lawns)
