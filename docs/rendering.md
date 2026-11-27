# Rendering and streaming

## Renderer (kept small)
- **Lighting:**
  - Forward PBR with 2 shadow cascades.
  - A Preetham sky, an env cubemap and SH.
  - 4× MSAA and ACES tonemapping.
- **Materials:** a baked material array (`materials`), plus the leaf bake
  ([trees.md](trees.md)).
- **Windows:** interior-mapped. Painted mullions are box-filtered.
- **Shadows:** the shadow pass uses a cheaper cut-out (alpha test is fill-bound there).
- **Sea:** a quad round the camera (50 km) that reads a copy of the scene depth.
- **Sky and clouds:** come after the scene ([sky.md](sky.md)).
- **Actors:** people and moving cars are drawn skinned (`skinned`, `skin.glsl`). A moving car
  is a body plus 4 wheel joints.
- **Profiling:** per-pass GPU timers. Shots print `gpu plants X ms, clouds Y ms, frame Z ms`;
  `--flyover` prints frame and section statistics.

## Streaming (`world`, `cell_meshes`)
- **Cells and rings:** 256 m cells in LOD rings of 250 / 1000 / 5000 m. A built-up LOD 0
  cell is about 15 MB on the CPU side.
- **Jobs:** cells are generated on worker threads. Uploads are spread over frames (4 MB per
  frame) and swapped in when complete.
- **GPU data:**
  - 32 B packed vertices (`vertex_pack`). uv stays float, since it is in metres.
  - One buffer per mesh: vertices, then uint32 indices.
- **LOD changes** dither over time (`lod_fade.glsl`) rather than popping.
- **Plants and parked cars** ride instancing per 64 m group, with their own distance LOD
  ([trees.md](trees.md)). Parked cars are plant models: their instance tint is the paint,
  which `pbr.vert` skips on glass, aluminium and rubber.

## Budget
- **Target:** a release flyover at ≥ 60 fps with p99 < 33 ms on the GTX 1650.
- **Recent flyovers:** about 120–150 fps and p99 13–15 ms. Plants and clouds are the
  variable parts.

## On purpose
- **Reversed Z and camera-relative rendering** keep 5 km views and 50 km of sea precise.
- **The renderer is re-made for a new game** rather than taught to forget a world
  ([decisions.md](decisions.md)).

## History
- **0–2:** PBR, shadows, sky, streaming.
- **5:** terrain, ocean, reversed Z.
- **9:** dither fades, 32 B vertices, index buffers, spread uploads (155 fps).
- **12:** cars instanced.
- **25–29:** plant and cloud cost work.
