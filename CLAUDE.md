# town — procedural coastal town (C++20 / OpenGL 4.6, no engine)

Plan & step list: `docs/ROADMAP.md` (read it first; it says which files each step touches).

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
./build/debug/town.exe --seed 42 --map out.png             # island map (terrain::debugMap), no window
./build/release/town.exe --flyover --shot out.png          # perf run: prints frame stats, shoots end pose
./build/debug/town.exe --building office --bseed 3 --view building --shot out.png  # one building, plaza west
```
Controls: left-click scene = capture mouse to look (Esc frees, Esc again quits) or hold RMB;
WASD, Q/E down/up, Shift fast, wheel = fly speed, Tab fly/walk, F5 reload shaders.

## File map
- `CMakeLists.txt` — fetches SDL3 3.2.30, GLM 1.0.3, ImGui 1.92.9; vendored glad/stb/doctest; `townlib` (pure code, tested), `town` exe, `town_tests`. `town_options()` = -Werror + Debug UBSan trap + `_GLIBCXX_ASSERTIONS`. Shader dir is baked in as `TOWN_SHADER_DIR` (source tree, for hot reload).
- `CMakePresets.json` — debug/release configure, build and test presets (clang, Ninja)
- `third_party/` — glad2 2.0.8 (GL 4.6 core), stb_image_write 1.19, doctest 2.5.2
- `src/main.cpp` — args (`--seed --view --shot --map --frames --lod-tint --flyover --building --bseed --blod`), named views `kViews` (default, closeup, materials, windows*, building*, interior, facade, downtown, suburb, beach, cliffs, hillside, rock, industry, farms, aerial, top; heights are above the ground, `placeView`), window/context (debug flag in Debug only), input, overlay (cell + draw stats, LOD tint), loop (World update → renderer upload/evict, 4 MB/frame budget), Optimus export
- `src/flyover.hpp` — flyover benchmark (`Fly` states, path above the plaza, `FlyoverReport`)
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
  origin (doubles); `TileCoord/CellCoord`, floor-div conversions, `Tile{use, zone, lotId}`,
  `zoneAt` (radial rings from `kTownCentre`), `planTile`
- `src/shadow.hpp` — sun shadow cascades (pure): 2 cascades split at 30/180 m, sphere-fit + texel-snapped
  ortho, 2048² each. `shadow::kSunDir` must match `kSunDir` in `common.glsl`
- `src/sh.hpp` — SH9 (pure): `cubeDir` (GL cube-face convention), project cubemap texels, cosine
  convolve (result = irradiance/π), evaluate
- `src/sky.hpp/.cpp` — bakes `bake_sky.frag` into a 128² RGBA16F cubemap (box-filtered mips = blur),
  reads back mip 2 → `sh::` irradiance. Rebaked on F5
- `src/material_id.hpp` — `enum class Material` (pure; = texture array layer, order matches
  `bake_material.frag`; Ground = terrain, blended with the Sand and Rock layers), `kMaterialTile` = 2 m per texture repeat
- `src/materials.hpp/.cpp` — bakes `bake_material.frag` into two 512² mipmapped arrays:
  albedo (sRGB rgb + roughness a), detail (normal xy, AO, metallic). Rebaked on F5
- `src/mesh.hpp/.cpp` — `MeshBuilder` (pure; carries `surface` + `windowId`): tri/quad/box, and in a
  `Frame` (wall axes; uv = frame xy so walls tile seamlessly): face, polygon, block, insetFrame,
  archedInset; gable/hip roofs, cylinder, cone, trimBand; `footprintWalls`, `repeatAlong`
- `src/scene.hpp/.cpp` — `Vertex` (pos, normal, uv in metres, tint, material id, windowId), `Surface`,
  `addQuad`/`addBox`, `buildTestScene()` (pure): brick 8 m cube, concrete 2 m box, material panel +
  sphere row at z 14/16.5 (sits in the empty plaza; ground comes from cells)
- `src/workers.hpp` — `Workers` jthread pool; runs the queued job nearest `setFocus` first; `cancel(key)`
- `src/world.hpp/.cpp` — owns the `terrain::Island`; `world::chooseLod` (rings 250/1000/5000 m to the cell's nearest point,
  64 m hysteresis on coarsening), `World::update(cameraXZ, budget)` → `Changes{uploads, evictions}`,
  `idle()`, `stats()`. Pure; meshes generated on workers, uploaded nearest-first within budget
- `src/gen/cell.hpp/.cpp` — `gen::planCell(seed, cell)` → `Placement{type, lot, front, seed}`
  (3×3-tile lots, 4-tile pitch; per 2×2 lot group one big building or one per lot; zone `Mix` =
  build/merge chance + type weights; plaza r 64 m empty), `generateCell(seed, cell, lod)` = ground
  quad + `generateBuilding` per placement. Rng per lot `hash(seed, cellX, cellZ, lotIdx)`, per group
  `hash(..., 1000 + firstLotIdx)`. Pads: lot grown to whole tiles; the building stands at its highest tile
  corner with a foundation skirt (round its ground-level outline) down to the lowest; lots below `kMinPadGround` or dropping > `kMaxPadDrop` stay empty; buildings shifted up
  by `Placement::base`. Overloads taking a seed build the `Island` (tests)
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
- `src/showcase.hpp/.cpp` — `Showcase`: ImGui panel for the showcase lot (show, type, seed + reroll,
  LOD, main params per type); main pushes `mesh()` to `Renderer::setShowcase` on change
- `src/renderer.hpp/.cpp` — `uploadCell/evictCell`, one GL buffer per cell + test scene, shared VAO,
  local AABB per mesh; each pass culls against its own frustum (camera, or cascade ortho box) and
  fills `Renderer::Stats` (meshes/triangles per pass).
  Camera-relative: render origin = camera's cell origin (xz), `uOffset` per mesh from doubles.
  Shadow pass (depth array, one FBO per layer) → 4× MSAA RGBA16F target:
  sky pass → PBR geometry → ocean → tonemap to window (camera pass in reversed Z, GL_GREATER). Test
  scene + showcase sit at the plaza height. Texture units: 1 shadow, 2 env, 3 albedo, 4 detail, 5 scene depth
- `src/ocean.hpp/.cpp` — `Ocean`: copies the MSAA depth (sample 0) to a texture, draws the sea quad with
  dual-source blending (final = colour + (1 − opacity) · scene)
- `shaders/` — `terrain.glsl` (Ground: grass / dune / dry + wet sand / triplanar rock by height, slope,
  world noise via `uRenderOrigin`), `ocean.vert/.frag` (sine + noise waves faded by footprint, Fresnel env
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
  `test_terrain_mesh.cpp` (level plaza, shared edges, deep sea empty, pads on dry gentle ground)
