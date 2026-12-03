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

### Far terrain and skyline

Far terrain uses 2 km and 8 km tiles out to 20 km and 60 km. A big tile
draws itself or its 16 subdivisions. Two larger levels extend coverage
to 1,000 km at altitude. Terrain vertices carry forest and crop colours.
Wide road ribbons and simplified roofs and towers preserve the megacity
layout. Use `megacity-wide` for the footprint, `megacity-skyline` for the
handoff, and `--lod-tint` to see cell levels.

### Streaming

The scheduler requests the target detail directly. Existing meshes remain visible
until the requested replacement has uploaded and the previous fade has completed. Reversed Z
and camera-relative positions keep distant views precise. See [cell scheduling and
budgets](../src/world.hpp), [far coverage](../src/far_mask.hpp) and
[LOD fades](../shaders/lod_fade.glsl).

## Reading a capture

Compare street-level captures with the [environment inspection views](environment.md#roads)
and use the [recorded flyover conditions](performance.md) for streaming comparisons.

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
- **Tree crowns.** Near crowns use see-through shells. Far crowns use solid
  cores. Positions stay fixed across levels. See [tree meshes](../src/gen/tree.cpp)
  and the [foliage depth pass](../shaders/pbr_depth.frag).
- Stable, opaque cell geometry uses early depth tests. Packed cell indices group
  fences, vehicle glass and foliage cut-outs for a separate draw. Fading cells and
  cells rendered with an active interior doorway keep fragment masking.
- **Sky.** Clouds sit 1.2?2.5 km up, cast ground shadows and freeze in screenshots.
  Close rays use smoothly varying steps and explicit coverage filtering before
  the half-resolution pass is composited. See [cloud rendering](../shaders/clouds.frag)
  and [compositing](../shaders/cloud_up.frag).
- **Time and resolution.** Play starts a minute into the day. The cycle has
  seven clock minutes of day and two of night with 25 clock-second fades.
  The clock runs at one fifth speed at night. Use
  `--time S` to reproduce lighting. Play and flyovers default to 1920?1080.
  Screenshots default to 1280?720. See [tonemapping](../shaders/tonemap.frag).

Use `--capture-fades` with a flyover and `--shot` to save frames while cell meshes fade.

[Daylight capture](checkpoints/90-fade-day.png) · [Night capture](checkpoints/90-fade-night.png) · [Lower pass for shadow comparison](checkpoints/90-fade-shadows.png)

The `town_generation` library returns seeded plans and mesh data.

The `town_render` library owns GPU resources and consumes loaded content and live poses.

The `town_stream` scheduler uses a content source for generation and owns request priority and residency.
