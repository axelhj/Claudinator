# Rendering

The renderer draws detailed cells around the camera, with far terrain and the
megacity skyline covering the view beyond them. See the [render pass
implementation](../src/renderer.cpp) for pass order and state.

## Levels of detail

Distance is measured to the nearest point of each 256 m cell at ground level.

| Cell level | Ground range | Terrain grid | Typical model changes |
| --- | ---: | --- | --- |
| 0 | Within 250 m | 32 × 32 quads, 8 m pitch | Recessed windows, trim, kerbs, grass and garden props. |
| 1 | 250 m to 1 km | 16 × 16 quads, 16 m pitch | Flatter windows and simpler façades, with sidewalks. |
| 2 | 1 km to 5 km | 8 × 8 quads, 32 m pitch | Painted windows where supported, bare carriageways and solid tree crowns. |

Road segments merge at the terrain grid pitch. Coarsening has 64 m of
hysteresis. Above 175 m the rings shrink, reaching about 1.6 km with only
coarse cells at 550 m.

### Per-model detail

People use detailed meshes within 15 m. Cars can show cabins within 120 m.
Trees switch near 100 and 270 m. Parked cars and vegetation are culled in
64 m groups. The coarsest cells retain distant trees and omit parked cars
and bushes. Moored boats follow cell levels, while moving boats switch
at 120 and 350 m. Each boat keeps its hull profile and waterline.
Grass tufts use crossed cards close to the camera. Around 10 m they dither to
a two-triangle card with the same rooted placement and procedural blades.
Ground shading carries green and dry patches past the tuft draw distance.
[Meadow capture](checkpoints/108a-meadow.png) · [On foot](checkpoints/108a-ground.png).

### Far terrain and skyline

Far terrain uses 2 km and 8 km tiles out to 20 km and 60 km. A big tile
draws itself or its 16 subdivisions. Two larger levels extend coverage
to 1,000 km at altitude. Terrain vertices carry forest and crop colours.
The coarser tile levels average woodland density over each vertex footprint.
The canopy colour shades forested rock as well as grass. Use
`megacity-parks-300km` and `megacity-parks-1000km` to inspect that colour from
the camera at those ranges. [300 km forest capture](checkpoints/137-forest.png).
Each metro has a filtered land-cover image in world coordinates. It stores
regional park footprints and estimated hardscape coverage. The same parks
reserve land in the local layout and supply the woodland generator. This
keeps their outlines independent of the terrain grid. Inspect the same park
using `--seed 42 --region 1 --view megacity-parks-1km`, `megacity-parks-10km`
or `megacity-parks-100km`. The last view uses a narrower field of view to
make the openings easy to inspect.
Wide road ribbons and simplified roofs use the same sites as the nearby
city. Far warehouse roofs sit 20 cm below their detailed counterparts so
the surfaces can overlap a cell boundary without fighting for depth.
Far tiles keep a seeded subset where the building count exceeds their
budget, favouring towers and warehouses. Use
`megacity-wide` for the footprint, `megacity-skyline` for the handoff,
and `--lod-tint` to see cell levels.

### Streaming

The scheduler requests each cell at its target level. The renderer keeps an installed
mesh until the replacement finishes uploading and the previous transition completes.
Far terrain covers cells until their first mesh finishes uploading and fading in.
The nearest fallback tiles and all cell terrain levels share 8 m height samples
along the cell boundaries. Coarse meshes add triangles around those boundaries
and keep their original grid spacing in the interior. Forest coverage shades
the fallback terrain at its actual elevation. Far roads, crop surfaces and
farm tracks follow the triangles of the terrain they cover.
Overlapping far tiles use a shared screen-space mask in the depth and colour
passes. Finer coverage grows over 650 ms while coarser terrain fills the
remaining pixels. An outgoing fine tile fades back into its replacement.
Reversed Z and camera-relative positions keep distant views precise.

Startup waits for nearby walkable cells and a coarse view to the horizon.
The rest of the terrain and city detail streams during play. During fast
travel, the streamer requests fallback coverage inside the cell rings and
gives uploads near the current camera priority.

`town_generation` provides the plan and mesh data. A [content source](../src/world_content.cpp)
supplies cells and far tiles to `town_stream`. The app passes loaded data and
[gameplay draw poses](../src/vehicle_draw.hpp) to `town_render`. The renderer owns uploads,
GPU residency and passes. See [far coverage](../src/far_mask.hpp) and
[LOD fades](../shaders/lod_fade.glsl).

## Reading a capture

Compare street-level captures with the [environment inspection views](environment.md#roads)
and use the [recorded flyover conditions](performance.md) for streaming comparisons.
Add `--capture-fades` to a flyover with `--shot` to save a sequence while cell
meshes are fading. `--flyover-fast` runs the descent at 8 km/s to test coverage
when the camera outruns detailed generation. Use `--time 60` and `--time 480` to
compare window light and shadow continuity. The seed 42 descent recordings show
  the warm window pattern at night and the ground and building handoff by day.
  [Daylight capture](checkpoints/90-fade-day.png) ? [Night capture](checkpoints/90-fade-night.png) ?
  [Lower pass for shadow comparison](checkpoints/90-fade-shadows.png)

- **Shadows.** Shadow cascades extend to 40 m and 320 m. Trees beyond the first
  cascade cast medium-detail shadows to 270 m. During a cell transition, its
  dominant mesh casts and the other gets a small receiver bias. See
  [shadow passes](../src/renderer_shadows.cpp).
- **Fine patterns.** Distant mullions and paving joints fade with their screen
  footprint. Painted fa?ades use a procedural texture for warm room lights.
  Some floors are lit throughout and others have scattered lit windows. The
  emission fades into haze between 4.5 and 10 km. Subpixel leaf and fence
  openings use dithering. See
  [surface shading](../shaders/pbr.frag) and [windows](../shaders/window.glsl).
- **Tree crowns.** Near crowns use see-through shells. In the middle distance,
  the side and overhead silhouettes switch with viewing angle. The four
  triangles per tree use the same positions, scales and tints as the near mesh.
  Camera distances from 1.25 to 2.2 km blend them into filtered ground cover.
  The impostor shader uses baked normals and diffuse lighting. See
  [tree meshes](../src/gen/tree.cpp)
  and the [foliage depth pass](../shaders/pbr_depth.frag).
- Stable, opaque cell geometry uses early depth tests. Packed cell indices group
  fences, vehicle glass and foliage cut-outs for a separate draw. Fading cells and
  cells rendered with an active interior doorway keep fragment masking.
- **Sky.** The cumulus field spans 1.2 to 3.1 km in elevation, with low puffs,
  taller groups, and open areas between them. The coverage bake carries an
  independent detail channel for breaking up the bases and sharpening the
  edges. The clouds cast ground
  shadows and freeze in screenshots. Close rays use smoothly varying steps and
  explicit coverage filtering before the half-resolution pass is composited.
  At a cloud entry the ray refines its current interval before accumulating
  light and extinction. The nearer sun tap uses the same eroded density as the
  view ray.
  [Coastal sky](checkpoints/101a-clouds.png) · [Sky above the lake](checkpoints/101a-lake-sky.png).
  [From below](checkpoints/104a-cloud-entry.png) · [Inside the layer](checkpoints/104a-cloud-flight.png).
  See [cloud rendering](../shaders/clouds.frag)
  and [compositing](../shaders/cloud_up.frag).
- **Time and resolution.** Play starts a minute into the day. The cycle has
  seven clock minutes of day and two of night, with 25 clock-second fades.
  The clock runs at one fifth speed at night. Use `--time S` to reproduce lighting. Play and flyovers default to 1920?1080.
  Screenshots default to 1280?720. See [tonemapping](../shaders/tonemap.frag).
