# Plan: procedural coastal island town (C++20 / OpenGL 4.6, no engine)

The why and the decisions; steps in `docs/ROADMAP.md`, files in `CLAUDE.md`, details in git
history and tests. Change a decision here when it changes in the code.

## Context
A seeded open world built from scratch: a sunny US-coast island town (Charleston / Savannah /
Galveston feel) — glass downtown behind a beach, pastel Victorian streets, industry and barns
inland, hills and a ridge — streamed in 256 m cells with LOD. The user is new to graphics and
Claude writes the code; sessions are short, so YAGNI, early results, few bugs. The player is
mostly on the ground: what the street shows matters most.

## How we work
- **Steps under ~7 min:** one idea, ~1–3 files; split anything bigger first. Several steps per
  request are fine when asked. Questions to the user as numbered plain text.
- **Every step:** debug build with zero warnings, `ctest`, **one** `--shot` reviewed, commit.
- **Stage end, or a step touching the renderer or streaming:** release flyover (≥ 60 fps,
  p99 < 33 ms on the GTX 1650), checkpoint shots in `docs/checkpoints/`, tag `stage-N`.

## What the user wants (reviews after stages 3, 6, 7; play asked before 10)
- No visible grids: streets curve, branch and end in cul-de-sacs; only downtown has a grid, an
  irregular one. Nothing lines up with the cells.
- Modest, varied, unevenly placed villas (1–3 storeys, 2–3 windows across), sheds and garages;
  downtown at human scale (high-rises 9–22 storeys on 18–34 m plots); many neighbourhoods.
- Varied fences, but none round fields; fields have crisp borders and rows up close.
- Mountains are slopes, not stairs; mixed trees and bushes, not only pines. Roads with kerbs
  and sidewalks are liked.
- **Play:** the third-person camera follows loosely, never fixed to the player: it orbits,
  swings behind the direction of travel after a moment, aims a little ahead of and above the
  player, and after standing still a while re-centres gently. Collision stays simple (jumping;
  steep hills stop you). Animation switches states smoothly and leaves room for combat items.
  Hit cars react physically, then head back to where they were going (FSM).

## Key decisions
- **Stack:** C++20, GL 4.6 core, SDL3, glad2, GLM, ImGui, doctest; MSYS2 Clang + Ninja. Own
  hash noise (bit-exact, no dependency). Jolt (physics). People are procedural, not assets.
- **Determinism:** everything is seeded by `rng::hash(seed, …)`, never by load order. One
  `town::Plan` per seed (island, neighbourhoods, roads, plots), shared read-only by workers.
  Generators are pure: `randomX(Rng&, …)` → params → `generateX(MeshBuilder&, params, lod)`.
- **World:** doubles for positions, cell-local float meshes, camera-relative rendering, reversed
  Z. LOD rings 250 / 1000 / 5000 m (a built-up LOD0 cell is ~15 MB); fog hides the far edge.
- **Renderer kept small:** forward PBR, 2 shadow cascades, Preetham sky, env cubemap + SH, baked
  material array, interior-mapped windows, 4× MSAA, ACES. The sea is a quad round the camera
  reading a copy of the scene depth.
- **Layout:** an island of blended landscapes with downtown at the origin behind a gentle beach
  (the island slides to fit, not the town); neighbourhoods 600 m apart with greenbelts; grown
  streets; a wandering ring road (330–650 m) through built land; plots along the streets.
  Roads are polylines of straight segments.
- **Not until needed:** ECS, scene graph, deferred renderer, editor, asset pipeline, splines.

## On purpose (looks odd in the code, but is intended)
- **Cell seams:** whatever crosses a cell edge is owned by one cell from world coordinates —
  roads in 8 m pieces by their middle, forest on a jittered 8 m world grid — and uses its own
  Rng stream, so neighbours meet exactly and LOD0/LOD1 place things identically.
- **Roads:** stacked by rank (ring 6 cm … street 1.5 cm) so the higher road covers a junction;
  height = highest ground within 4 m + 0.12 m. Junctions are shared vertices. Sidewalks are cut
  back from other carriageways and closed by corner pieces; bends are mitred; cul-de-sacs get bulbs.
- **Buildings** are built at the origin facing +z, then turned; the pad is the highest ground
  under the footprint with a skirt down. Houses and barns sit a few degrees askew.
- **Draped on the LOD's own triangles:** crop fields (clipped, so borders are sharp), farm tracks and grass
  tufts. Terrain uv.x is the 4 m slope (far LODs keep their rock). Border noise is rotated or
  warped, else it shows axis-aligned patterns.
- **Cut-outs** (fences, leaf cards) are single quads patterned in the shader, dithered when finer
  than a pixel; the shadow pass uses a cheaper cut-out (alpha test is fill-bound there).
  Painted mullions are box-filtered by pixel footprint (they aliased into speckle).
- **Plants:** LOD by camera distance per 64 m group, not the cell ring. Within 120 m each crown
  cluster is an inner see-through shell of tiled leaves (needles on pines) with cut-out leaf
  cards through and round it (as before step 20, now cheap: see below; an opaque dark mass
  looked like a ball from below); beyond, a few coarse 20-triangle see-through shells of tiled
  leaves (`foliage.glsl` bakedShell, uv in leaf cells, each face projected along its main
  axis) round dark cores (pines: a dark cone in four tiers of needle shells). Every model mesh is split into its opaque
  part, drawn first with `pbr_solid.frag` (early depth tests: a `discard` anywhere in a shader
  makes the GPU shade hidden fragments too) and culled, and its cut-out part (cards, moss,
  fronds) drawn after: first their depth alone (`pbr_depth.frag`), then shaded with an early
  equal depth test, so overlapping leaves are lit once per pixel, not once per layer. The leafy
  patterns are baked once into a texture array (`bake_leaves.frag`, `Materials::leaves`), not
  looped per pixel. Near trees filling the screen cost 6-8 ms before both, 1-2 ms after. The
  pre-pass is the big part: without it far cards (drawn once, `discard` so no early depth)
  cost 3x. A dense forest seen from above is the dear view (hillside: plants 10 ms). Palms keep billboards (one quad
  turned to the viewer plus a top quad, impostors baked premultiplied). Foliage normals are
  crown-shaped and never flipped.
- **City ground:** downtown is paved with 4 m concrete slabs (terrain uv.y = paved, from
  `gen::CityGround`; the terrain shader draws the slabs) out to 40 m from a street; the plaza
  and 7 % of downtown plots are parks (no building, trees on a loose grid, bushes, a hedge
  with a gap in each side).
- **Sky after the scene:** the sky pass fills only pixels left at far depth (GEQUAL). Clouds
  are a layer in the world (1.2 to 2.1 km), marched in their own pass over everything after
  the sea, each ray clipped to the layer and to the opaque depth, so the camera flies into
  and over them (nothing built reaches the base, so the sea needs no depth of its own). Big
  steps through clear air, short ones (30 m, more with distance) once inside a cloud, so the
  per-pixel jitter is no coarse grain up close. Marched at half resolution (`cloud_pass`),
  then composited weighting the four texels round a pixel by their depth (edges stay sharp
  at buildings): a third of the cost. The
  far plane grows with height (`Camera::far`, up to 50 km). Shots freeze the cloud clock; the
  env cubemap is re-rendered every 0.5 s from the camera (clouds move), SH only on F5.
- **Colliders:** the ground is the LOD0 terrain + road triangles themselves (not a heightfield),
  so feet sit on what is drawn, kerbs included; buildings are one box each round the main body
  (porches stay walkable). Only the 3×3 cells round the player have colliders.
- **Cars are plant models:** parked cars ride the plant instancing (models after the grass), so
  they stream, cull and fade with the cells; the instance tint is the paint, which pbr.vert
  skips on glass, aluminium and rubber. They have 2 LODs, like plants.
- **People are code:** a 20-bone human rig sized by sex, height and girth, identity rest
  rotations (so clip rotations are about the character's axes), clips authored as key poses
  with the legs solved by IK (feet planted, torso upright, arms calm: the user's ask). Bodies are
  elliptic tubes blended across joints, painted per triangle so clothes have crisp edges.
  24 variants per seed (0 = the player), one skinned mesh each. Clips play in place (the
  controller moves the body); aiming blends the Aim clip on the right-arm mask. Skin weights
  are quantised to sum to exactly 255 (matrices carry the render offset).
- **Cars round the player:** parked cars in the collider cells are dynamic boxes that sleep
  until touched; once moved (or driven) the car is drawn from its body through the skinned path
  (body + 4 wheel joints) and its instance's scale is zeroed. Knocked cars go back to their slot
  when the cell's colliders drop; driven cars stay until 400 m away. Ground friction is 0.8.
- **Arcade cars:** four-wheel drive, tyre friction 2-3x Jolt's (it grips with sqrt(tyre x
  ground)), the rear gripping more than the front so the tail stays put; steering narrows only
  a little with speed. 0-72 km/h in 2.7 s, a 20 m turning circle radius at 65 km/h, 2.5 deg slip (tests).
  Stable: the centre of mass sits 0.12 m up (below the axles), downforce grows with speed
  squared (0.8 g at 30 m/s), and 1.5 g more gravity in the air, so a full-lock turn at 140
  km/h keeps four wheels down (was 60 deg on two, held up by Jolt's roll limiter) and a hump
  is a hop. Stiffer anti-roll bars made the car unstable.
  The follow camera's cast hits other cars; in a car it may not look up past level, so it
  stays over the roof.
- **Fences round the player:** each cut-out panel in a collider cell is a 20 kg board, asleep
  where it stands until hit (car, player, body), then it falls loose. Knocked panels are drawn
  skinned (bit 31 of the id) and cut out of the cell mesh where they stood (48 nearest holes,
  `fence.glsl`; the posts stay; the shadow of the baked panel stays). Hedges and walls are
  static boxes; tree trunks and bushes static cylinders (one compound body per cell).
- **Traffic only near the player:** every traffic car is a Jolt vehicle (crashes are physical),
  spawned 70–200 m away on lanes over loaded colliders and removed past 260 m; none exist in fly
  mode. Drivers sense along their route, not a straight ray, so bends work. Junctions are held
  first come, first served, with a 6 s patience so nothing deadlocks.
- **Pedestrians are cheap:** walkers follow the sidewalk graph, standing on the colliders by a
  ray down; each has its own Animator and one of the people variants. Their body is a kinematic
  capsule on its own layer that only the player (and rays) meet: cars don't hit it (a car would
  stop dead on it), they knock the walker over by footprint (over 3 m/s), and people shove each
  other aside by steering, not physics. They wait at crossings (12 s patience), mostly turn
  corners rather than cross.
- **Ragdolls only while down:** knocked over (car, shot, sprinting player) a person becomes an
  11-part Jolt ragdoll from the animated pose; when it lies still (3 s for walkers, 2.5 s for the
  player) the animator takes the ragdoll's pose in a frame under the hips and plays getting up
  from the back (Death backwards) or from the front (GetUpFront). Wheels never meet people or
  limbs (cars would climb them).
- **Shots are rays from the camera**, not from the gun (the crosshair is what hits). A tyre
  hit goes flat (smaller wheel radius, less grip). **Crash kicks** are faked: a car meeting a
  car or a wall over 5 m/s gets an up, sideways (by its own normal, so a head-on pair parts)
  and spin velocity, once per 0.6 s.
- **A new game rebuilds everything:** World, People and Play are one `Game` per seed (main.cpp);
  the renderer is re-made too (drops every streamed cell, re-bakes in a second or two) rather
  than taught to forget a world.
- **LOD switches dither** (`lod_fade.glsl`) instead of popping: trees by distance, cells by time.
- **GPU data:** 32 B packed vertices (uv stays float: it is metres); one buffer per mesh,
  vertices then uint32 indices, filled 4 MB per frame and swapped in when complete.
