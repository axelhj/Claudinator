# Roadmap

Full plan with rationale: `~/.claude/plans/opus-i-m-on-windows-twinkly-dolphin.md`.
Steps take about 20–30 min each (⚠ = likely to run over). Every step: debug build green with
zero warnings, tests pass, `--shot` screenshot reviewed, commit. Tag at each stage end.

Key decisions: 8 m tiles, 256 m cells (32×32 tiles), 64×64 cells world; flat ground (y = 0)
until stage 6 via `groundHeight(tile)`; generators are `randomize(Rng&)` → `generate(Params, Lod)`,
seeded by `hash(seed, cellX, cellZ, idx)`.

Status: [x] done, [ ] todo.

## Stage 0 — Build gate
- [x] **0a** git, presets, SDL3/GLM fetched, glad vendored, GL 4.6 core debug context, clear colour.
  Files: `CMakeLists.txt`, `CMakePresets.json`, `src/main.cpp`, `third_party/glad/`
- [x] **0b** ImGui overlay (frame time, `GL_RENDERER`), GL debug callback that asserts, `NvOptimusEnablement`.
  Files: `CMakeLists.txt`, `src/main.cpp`, `src/gl.hpp/.cpp`
- [x] **0c** Fly/walk camera, shader hot reload (F5) + `#include`, `--shot`, doctest + ctest, lit cube on a plane. **Tag stage-0.**
  Files: `src/main.cpp`, `src/camera.hpp`, `src/renderer.hpp/.cpp`, `src/shader_src.*`, `shaders/`, `tests/`, `third_party/stb/`, `third_party/doctest/`

## Stage 1 — Lighting
- [x] **1a** PBR forward, sun, tonemap, fog. Files: `src/renderer.*`, `shaders/pbr.*`, `shaders/common.glsl`
  (also: 4× MSAA HDR target + `tonemap.frag` (ACES), placeholder gradient `sky.frag` that fog shares)
- [x] **1b ⚠** Sun shadows, 2 cascades, PCF. Files: `src/renderer.*`, `shaders/shadow.vert`, `shaders/pbr.frag`
  (also: pure cascade fitting in `src/shadow.hpp` + `tests/test_shadow.cpp`, `shaders/shadow.frag`, `closeup` view)
- [x] **1c** Analytic sky (replaces `skyColor()` in `common.glsl`), reflection cubemap, SH ambient
  (replaces `ambientIrradiance()`), baked material array + test row. **Tag stage-1.**
  Files: `src/sky.cpp`, `src/materials.cpp`, `shaders/sky.frag`, `shaders/bake_*.frag`
  (also: pure `src/sh.hpp` + `tests/test_sh.cpp`, `src/material_id.hpp`, test scene moved to
  `src/scene.*` with uv + material id per vertex, `materials` view)

## Stage 2 — Grid + streaming
- [x] **2a** `grid.hpp`, `rng.hpp`, tests. Files: `src/grid.hpp`, `src/rng.hpp`, `tests/test_rng.cpp`, `tests/test_grid.cpp`
  (world centred on origin: cells −32..31; zones = radial rings; `groundHeight` moved out of camera)
- [x] **2b ⚠** Workers, residency, LOD rings + hysteresis, upload budget, eviction, placeholder boxes, camera-relative.
  Files: `src/workers.hpp`, `src/world.*`, `src/gen/cell.*`, `tests/test_world.cpp`
  (also: renderer draws per-cell meshes with `uOffset` from the camera's cell origin; test scene
  lost its big ground + fog pillars (cells have ground, plaza r 64 m kept empty); `--shot` waits
  for idle; `--lod-tint`, `aerial` + `top` views. ~87 fps release in `aerial`, no culling yet)
- [x] **2c** Per-cell frustum culling, near-only shadows, stats, flyover shot. **Tag stage-2.**
  Files: `src/cull.hpp`, `tests/test_cull.cpp`, `src/renderer.*`, `src/main.cpp`
  (every pass culls mesh AABBs against its own frustum; shadow cascades use the light's ortho
  box, so ~12 cells cast. `--flyover` = scripted 3.6 km pass at 180 m/s after streaming idles,
  vsync off, prints frame stats: release ~690 fps avg, p99 2.8 ms, max pending 4)

## Stage 3 — Buildings with varied windows (priority)
- [x] **3a** MeshBuilder kit + validity tests. Files: `src/mesh.*`, `tests/test_mesh.cpp`
  (also: `Vertex::windowId` (attr 5, flat to pbr.frag), `Frame`/`Rect`/`footprintWalls`, archedInset,
  shared checks in `tests/mesh_checks.hpp`: winding vs normal, closed, divergence volume, outward)
- [x] **3b ⚠** Window library + showcase wall. Files: `src/gen/windows.*`
  (also: `windows_compound.cpp` (addBay, addDormer, showcase wall at z −34 in the test scene),
  `shaders/window.glsl` (per-windowId blinds/curtains, lit rooms, coating), views `windows`,
  `windows-close`, `windows-right`; `tests/test_gen.cpp`)
- [x] **3c** Facade layout (rhythm, ground/top floors, LOD1/LOD2). Files: `src/gen/facade.*`
  (also: `FacadeSpec` (A/B rhythm bits, symmetric, swapEvery, groundOwn, door, topOwn, corner),
  LOD2 = flat regions whose windowId bit 31 packs the module → `paintedWindow()` in window.glsl
  (box-filtered, fades to mean far away); `defaultDoor()`; `facade` view: LOD 0/1/2 side by side)
- [x] **3d** Office. `src/gen/office.cpp`
  (also: `src/gen/building.*` (types, `Footprint`, dispatch `generateBuilding`, `facadeAround`,
  `flatRoof` + parapet, `hvacUnit`), showcase lot west of the plaza: `--building T --bseed N
  --blod L`, views `building`/`building-far`; styles curtain / ribbon / punched precast)
- [x] **3e** High-rise. `src/gen/highrise.cpp`
  (also: facade strips for curtain/ribbon upper floors (one glass quad per storey, uv.x = pane
  count, pbr.frag derives a per-pane id keeping the floor's "tenant" bits 20..27), full-height
  fins, `detailFloors` (LOD0 detail only ~30 m up, counted from the street); podium, 1-3
  setback tiers, crowns flat/spire/pyramid/stepped/mast; 10-40k vertices per tower at LOD0)
- [x] **3f** Victorian. `src/gen/victorian.cpp`
  (front/side/hip roofs with gable siding, bay windows + door on the front only, porch with
  posts/rail/steps, dormers on the front slope, attic window in a front gable, turret with cone,
  chimney, corner boards; `frontBox()` in building.cpp places a box relative to its street side)
- [x] **3g** Barn-house. `src/gen/barn.cpp`
  (gambrel (own closed solid) or gable, gable end to the street, braced sliding doors + track,
  loft door + hay hood, sparse four-pane windows, cupola; shared `wallWithOpenings` in building.cpp)
- [x] **3h** Warehouse. `src/gen/warehouse.cpp`
  (corrugated hall on a plinth, 1-4 dock-high roll-ups with seals/bumpers/canopy, 2-storey
  ribbon-window annex at a front corner, skylight grid; 2.2 m apron for the canopy)
- [x] **3i** Zone placement, showcase view, reroll. **Tag stage-3.** `src/gen/cell.cpp`
  (`planCell` → `Placement`s: per 2×2 lot group one big building (downtown 70%, industrial 40%)
  or one per lot; zone mixes high-rise/office → office → Victorian → warehouse → sparse barns;
  single-lot rows face each other in pairs (street at z = 64j + 36). `BuildingParams` +
  `randomBuilding`; `src/showcase.*` ImGui panel: type, seed + reroll, LOD, main params.
  Views `downtown`, `suburb`, `industry`, `farms`; `--shot` prints residency/MB.
  Memory: LOD0 town cell 30-50 MB, LOD1 2-4, LOD2 < 1 (52-byte non-indexed vertices), so LOD
  rings shrank to 250/1000/5000 m: ~720 MB resident, flyover 132 fps avg, p99 25 ms (was 690
  with boxes; spikes = one whole LOD0 cell uploaded in a frame).
  Next: if memory/upload spikes bite, pack vertices (~24 B: half pos offsets, oct normals,
  unorm tint) + index buffers, and split big uploads across frames.)

## Later (re-plan briefly when reached)
4 roads/lots/fences · 5 polish (SSAO, LOD fade, interior mapping) · 6 terrain + water ·
7 vegetation · 8 third person + Jolt · 9 animation · 10 clouds, vehicles, missions
