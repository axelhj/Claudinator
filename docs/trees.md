# Trees and plants

The most fought-over part of the renderer: plants are where looks and frame time pull
hardest against each other.

## What is drawn
- **Models:** broadleaf, live oak and pine trees, plus bushes, palms and grass. They are
  instanced from a few models per kind (`gen/tree`, `bush`, `plants`, `plant_parts`). The
  instance tint and scale vary each tree.
- **LOD by camera distance** per 64 m group, not by the cell ring:
  - **Within 120 m (LOD 0):** each crown cluster is an inner see-through shell of tiled leaves
    (needles on pines), with cut-out leaf cards through and round it.
  - **Beyond (LOD 1):** a few coarse 20-triangle see-through leaf shells round dark cores. Pines
    are a dark cone in four tiers of needle shells.
  - **Far:** baked impostors.
- **Palms** keep billboards: one quad turned to the viewer plus a top quad, with impostors
  baked premultiplied.
- **Shells:** a shell's uv is in leaf cells, each face projected along its main axis
  (`foliage.glsl`, `bakedShell`).
- **Normals** are crown-shaped (they point away from the crown's centre) and never flipped,
  so a crown shades as one soft volume.
- **Placement:**
  - Trees keep 0.5 m off every building, the neighbouring cells' too. A tree that would reach
    a wall shrinks, and one that would fall under 0.45 scale is left out.
  - Scale is 0.7–1.15.
  - Forest keeps off roads, plots and farm tracks.

## Why it is drawn this way
- **Opaque and cut-out parts are split.** Each model mesh splits into an opaque part and a
  cut-out part (cards, moss, fronds). A `discard` anywhere in a shader makes the GPU shade
  hidden fragments too.
  - The opaque part draws first, with `pbr_solid.frag` and early depth tests, and is culled.
  - The cut-out part draws in two passes: depth alone (`pbr_depth.frag`), then shading under
    an equal depth test with depth writes off, so overlapping leaves are lit once per pixel,
    not once per layer.
  - `invariant gl_Position` keeps the two passes' depths identical.
- **Leaf patterns are baked:** once, into a 1024² texture array (`bake_leaves.frag`,
  `Materials::leaves`), instead of being looped per pixel. 1024 keeps leaves sharp within a
  metre or two. No closer LOD exists: up close, the texture is what blurs.
- **Cost:**
  - Near trees filling the screen cost 6–8 ms before the bake and the pre-pass, and 1–2 ms
    after. The pre-pass is the big part: without it, far cards cost 3×.
  - A dense forest seen from above is the expensive view (hillside: about 10 ms of plants).

## On purpose
- **No opaque lumps inside crowns:** a dark solid mass looked like balls from below. Inner
  shells are see-through; only far LOD cores are dark and opaque.

## History
- **8:** instanced trees, bushes, grass, impostors, the canopy shell.
- **20:** cheap opaque blobs. Plants 1.4 → 0.5 ms, but they looked poor.
- **22:** leaf cards back on knobbly blobs, plus moss.
- **25:** the pre-pass and baked leaves (about double the fps near trees).
- **26:** LOD 0 out to 120 m again.
- **28:** see-through inner shells.
- **30:** the 1024 bake.
- **31:** pruning against buildings. Flyover plants: 1.6 ms average, 6.5 ms p99.
