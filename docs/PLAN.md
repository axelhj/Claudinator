# Plan: procedural coastal island town (C++20 / OpenGL 4.6, no engine)

The why and the decisions. The step list and status live only in `docs/ROADMAP.md`; the file
map is in `CLAUDE.md`. Change decisions here when they change in the code.

## Context
A procedurally generated open world built from scratch: a sunny US-coast town (Charleston /
Savannah / Galveston feel) on an island. A glass downtown behind a beach, offices, pastel
Victorian streets, a steel industrial estate and barns inland, hills and a mountain ridge.
Everything comes from a seed and is streamed in 256 m cells with LOD.
- The user is new to graphics programming; Claude writes all the code.
- Sessions last tens of minutes; YAGNI, early results, few bugs.
- The player is mostly on the ground, so what is seen from the street matters most.

## How we work
- **Steps under ~7 min:** one idea, about 1–3 files, one screenshot. Anything bigger is split
  before it starts. Several steps per request are fine when the user asks.
- **Per step:** debug build with zero warnings, `ctest`, **one** `--shot` reviewed, commit.
- **Stage end, or a step that touches the renderer or streaming:** also the release flyover
  (≥ 60 fps, p99 < 33 ms on the GTX 1650), checkpoint shots in `docs/checkpoints/`, tag
  `stage-N`.
- Files stay under 400 lines. Pure generators (no GL) for all procedural code.
- Questions to the user as numbered plain text.

## What the user wants it to look like (reviews after stages 3 and 6)
- No obvious grids. Streets curve, branch and end in cul-de-sacs; only downtown has a grid, and
  an irregular one. Nothing lines up with the 256 m cells (they are a rendering aid).
- Houses: fewer, unevenly placed, varied in size; villas 1–3 storeys, 2–3 windows across (4 is
  rare), never very wide. Sheds and garages in yards. No slabs under buildings.
- Fences matter and must not be monotone, but not round fields (looked weird; review after 7).
  Fields have crisp borders and rows up close.
- Downtown at a human scale (review after 7): high-rises about 9–22 storeys on 18–34 m plots,
  not a wall of 40-storey slabs with hundreds of windows each. Many neighbourhoods.
- Mountains are slopes, not stairs. Trees should not be only pines; bushes too.
- Roads are liked: kerbs and sidewalks make scenes more interesting.

## Key decisions
- **Stack:** C++20, OpenGL 4.6 core, SDL3, glad2, GLM, ImGui, stb_image_write, doctest;
  MSYS2 Clang 21 + Ninja, `-static`, Debug with UBSan trap + `_GLIBCXX_ASSERTIONS` +
  `-Wall -Wextra -Werror`. Jolt (physics) and cgltf (skinned characters) come later. Own
  hash-based noise (`noise.hpp`), not FastNoiseLite: bit-exact and no dependency.
- **Grid:** 8 m tiles, 256 m cells for streaming, LOD and terrain heights; 64×64 cells centred on
  the origin. World positions are doubles; meshes are cell-local floats; rendering is
  camera-relative.
- **Generators:** `randomX(Rng&, …)` → params → `generateX(MeshBuilder&, params, lod)`, seeded by
  `rng::hash(...)` so results don't depend on load order. The town layout is one `town::Plan`
  per seed (island, neighbourhoods, roads, plots), built once and shared read-only by workers.
- **Renderer (reduced):** forward PBR, 2 sun shadow cascades, Preetham sky, env cubemap + SH
  ambient, procedurally baked material array, interior-mapped windows, 4× MSAA, ACES tonemap,
  height fog. Reversed Z. The sea is a quad round the camera with normal-only waves, reading a
  copy of the scene depth for clarity and foam.
- **LOD rings:** 250 / 1000 / 5000 m with 64 m hysteresis; fog 5.5e-4 hides the far edge.
- **Terrain:** an island of blended landscapes (coastal plain, rolling hills, mountains with a
  ridge; terraced cliffs only in a few noisy bands) by soft Voronoi weights. Downtown at the
  origin behind a gentle beach 600 m away; the plaza is levelled.
- **Neighbourhoods:** 600 m apart (820 m from downtown, so the ring has room); zone, frame angle
  (15° steps), noisy reach, density; greenbelts along
  borders, the beach and steep ground. Streets are grown polylines (collector + branches);
  downtown an irregular grid. Plots line the streets.
- **Roads:** ring road and arterials are polylines of straight segments (no splines). The ring
  is an arc open to the beach whose radius wanders with 1D noise (330–650 m) and bends in to
  stay 80 m inside downtown's border with other neighbourhoods; downtown reaches 100 m past
  it, so it runs through built land with plots on both sides. Street ends near it run on to it.
- **Fences** follow plot edges with a palette per neighbourhood varied per owner; post-and-rail
  along arterials through farmland; field edges stay open. One generator `fenceRun(polyline, spec, lod)`.
- **Vegetation:** broadleaf round-crown trees and live oaks, palms and palmettos near the
  coast, pines on the mountains, bushes and azaleas in gardens, grass tufts near. Instanced
  meshes within 120 m, baked impostor billboards to the LOD1 ring, a canopy shell in LOD2 cells.
- **Not built until needed:** ECS, scene graph, deferred renderer, editor, asset pipeline, save
  files, splines.

## On purpose (looks odd in the code, but is intended)
- **Roads are cut into 8 m pieces;** a cell draws the pieces whose middle it holds, and coarser
  LODs merge them, so neighbouring cells meet exactly at any LOD.
- **Roads stack by rank:** ring 6 cm, arterial 4.5, collector 3, street 1.5 cm above their base
  height, so the higher-ranked road covers a junction; painted lines stop where another
  carriageway lies. Road height = highest ground within 4 m + 0.12 m (no road sinks).
- **Junctions are shared vertices:** a street that joins another ends on a point that is also
  inserted into the street it meets; arterials end on street vertices.
- **Sidewalks are cut a sidewalk width back from another road's carriageway** (1 m steps),
  with kerb faces and skirts; at shared junction vertices a corner piece fills the gap from the
  exact cut points (fan from the outer corner, kerb on an arc, asphalt under the arc). At bends
  the strips are mitred on the bisector instead. Cul-de-sacs get a turning bulb with a
  sidewalk ring open where the street comes in.
- **Painted mullions are box-filtered** over the pixel footprint and fade to their mean
  coverage (and a flat normal) once a pixel spans much of a pane; unfiltered, they aliased into
  speckle on distant and grazing glass facades. `--off` and the overlay switch features off.
- **Plots** are placed in order along each street side, rejected if they overlap a road
  corridor or an earlier plot; neighbours with no gap share a side line that only one fences.
- **Buildings** are generated at the origin with the street at +z, then turned and moved; the
  pad height is the highest ground under the building's own footprint (not the plot), with a
  foundation skirt down to the lowest. Houses and barns are a few degrees askew.
- **Fences** are single cut-out quads (pattern in `shaders/fence.glsl`, chosen by windowId),
  discarded in the shadow pass too and dithered where finer than a pixel; panels step down
  slopes; none at LOD2.
- **Crop fields** are clipped to the terrain's own triangles at each LOD and draped a few cm
  above, so their borders are sharp lines; a grass margin sits between.
- **Terrain uv.x is the 4 m slope,** not a texture coordinate, so far LODs keep their rock.
- **Noise is rotated or warped** everywhere it draws borders: value-noise contours and short
  texture repeats show up as axis-aligned patterns otherwise.
- **The island slides,** not the town: its coast is placed 600 m from the origin.
- **Plant mesh LOD follows the camera distance per instance group** (64 m chunk), not the
  cell's LOD ring: trees switch to billboards at 120 m even inside a LOD0 cell.
- **Tree billboards are one quad turned to the viewer** (to the sun in the shadow pass) plus a
  level top quad faded by view angle and hidden from below; crossed quads showed each crown
  twice. Impostors are baked premultiplied (no dark mip fringes) and un-premultiplied in the shader.
- **Foliage normals are crown-shaped and never flipped** on back faces; leaves get wrapped
  diffuse and always sample the shadow map, so a crown shades as one volume.
- **Leaf cards cast a cheaper cut-out** (one blob per cell) than they show; the full pattern in
  both shadow cascades doubled the worst frames.
- **Forest sits on a jittered 8 m world grid,** each square owned by the cell holding it, so
  forests continue across cell edges and don't depend on load order. Back-yard and street
  trees use their own Rng streams, so LOD0 and LOD1 cells place them identically.
- **LOD switches dither instead of popping:** both LODs draw, each keeping the complementary
  half of a screen-noise threshold (`lod_fade.glsl`); trees by their own distance (so a 64 m
  group straddling 120 m draws both meshes), cells by time since the new LOD arrived. Shadows
  of cells switch at once.
- **Packed vertices keep uv as floats** (uv is metres, up to a few hundred), so 32 B, not 24.
- **A cell mesh is one buffer: vertices, then uint32 indices.** It is allocated when World
  hands it over and filled over several frames; it replaces the old LOD only when complete.
- **Grass stands on the LOD0 terrain triangles** (same diagonal as `terrain_mesh`), not on
  `Island::ground`, so tufts neither float nor sink between vertices.

## Lessons
- A built-up LOD0 cell was 30–50 MB with 52 B vertices and no indices, hence the 250 m LOD0
  ring; packed 32 B vertices (stage 9b) and indices (9c) cut that to about 15 MB.
- Whole-cell uploads caused ~25 ms frames in the worst 1 %; since stage 9 meshes are ~40 %
  of their old size and are written 4 MB per frame, and plants are what is left in the worst
  frames.
- With 0.1 m near and standard depth, water thickness quantised into stripes: reversed Z.
- Alpha-tested foliage is fill-bound in the shadow maps (no early-z with discard): keep the
  shadow cut-out cheap; per-fragment leaf loops there cost ~25 ms in the worst frames.
