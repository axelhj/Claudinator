# Roadmap

The only step list. How we work, the decisions and what is on purpose are in `docs/PLAN.md`;
details of finished steps are in git history (tags `stage-N`).

## Done
- **0–2** Build gate, PBR lighting (shadows, sky, SH, baked materials), cell streaming with LOD rings.
- **3–4** Buildings (office, high-rise, Victorian, barn, warehouse; facades at 3 LODs; showcase
  panel), interior-mapped windows.
- **5** Island terrain, ocean, reversed Z, 5 km range.
- **6, 6R** Neighbourhoods, ring road and arterials, road meshes, fences, farms; review fixes:
  grown streets, frontage plots, smaller villas, sheds, draped crop fields.
- **7, 7E** Polish (filtered mullions, wandering ring road, sidewalk corners); review fixes:
  downtown at half the scale, open field edges, neighbourhoods 600 m apart.
- **8** Vegetation: instanced trees, bushes and grass, gardens, forests, impostors, canopy shell.
- **9** Memory + smoothness: LOD dither fades, 32 B vertices, index buffers, uploads spread over
  frames. Flyover 155 fps, p99 23.6 ms, resident 80 MB.
- **10** Clouds: baked tiling coverage, marched cumulus slab in the sky pass, cloud shadows,
  clouds in the env cubemap. Flyover 134 fps, p99 25.4 ms, sky 0.5 ms.

## Known issues
- Plant drawing (leaf cards, LOD0 trees) makes the worst frames (GPU plants p99 17 ms).
- Ocean swells streak at grazing angles; asphalt looks navy in sun; green crop rows look like
  striped lawn; some cliff bands still look stepped; distant glass towers show per-pane noise;
  the canopy shell reads as lumps from low angles; office neighbourhoods grow few streets.
- Not yet in a step (user, after stage 9):
  - Roads: on hills some flat low-poly discs (likely cul-de-sac bulbs or junctions, flat at one
    height) stand above the slope while joining the next road; ~10 cm gaps in the vertical
    sides between road pieces; sidewalks have gaps at some edges, though some turns and
    junctions join nicely.
  - Layout: some neighbourhoods and houses have no road or dirt road to them.
  - Plants: trees sometimes cut into buildings; all trees are rather large (want smaller and
    more varied sizes); air shows where branches leave the trunk.
  - Buildings: porch railings and pillars are badly placed; with a porch, the bottom of the
    door glitches in one spot.

## Next
Each stage is split into steps under 7 min when reached (10 is); the arrows are its rough
steps. The feel the user asked for is under "Play" in `PLAN.md`.
- **11 Third person + Jolt:** Jolt via FetchContent, fixed-step `physics` world → colliders near
  the player (terrain heightfield, road triangles, building boxes) → `CharacterVirtual` capsule
  (walk, run, jump, ~45° slope limit, kerbs as steps; capsule drawn; Tab = free fly) → follow
  camera on springs (pure, tested) → camera collision (sphere cast, pull in fast, out slowly).
- **12 Parked cars:** `gen/car` (sedan, hatchback, pickup, van; 3 LODs; showcase view) → paint,
  glass and tyres, colour per car → slots along kerbs, in driveways and at farms (pure, owned by
  cell) → instanced drawing with distance LOD → static colliders near the player. Cars are
  objects, not cell mesh, so 14 can drive and knock them.
- **13 Player animation:** CC0 glTF character with locomotion and armed clips (cgltf) → GPU
  skinning (shadows too) → clip sampling and pose blending (pure) → locomotion FSM with
  crossfades (idle / walk / run by speed, jump, fall, land, turn rate) → upper-body layer and
  hand socket for items (equip, holster, aim).
- **14 Driving:** Jolt wheeled vehicle from the car's params → enter / leave, car camera →
  parked cars wake as dynamic bodies when hit.
- **15 Traffic:** lane graph from the plan's roads (pure) → cars spawned in a ring round the
  player, keeping gaps and yielding at junctions → driver FSM (cruise, follow, yield, crashed,
  recover, rejoin route); cars near the player are Jolt vehicles, so crashes are physical.
- **16 Pedestrians:** sidewalk graph with crossings → walkers on the player's rig (instanced
  skinning) → FSM (walk, wait, dodge, flee, knocked down, get up, carry on).
- **17 Missions.**
