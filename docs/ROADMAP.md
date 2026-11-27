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
- **11** Third person: Jolt 5.3, collider cells round the player, CharacterVirtual capsule,
  follow camera on springs with sphere-cast collision; Tab play / fly, `--play`.
- **12** Parked cars: sedan, hatchback, pickup, van (2 LODs, `cars` view) instanced like
  plants, kerbside / house / warehouse / barn slots per cell, box colliders. Flyover 122 fps,
  p99 28.6 ms.
- **13** Player animation: CC0 robot (glTF via cgltf), GPU skinning in both passes, locomotion
  FSM (idle / walk-run blend by speed / jump / fall / land, crossfades, lean), right-arm aim
  layer with a shoulder camera, item in hand or at the hip (F, right button), `--act`.
  Flyover 119 fps, p99 27.9 ms.
- **14** Driving: Jolt wheeled vehicle sized from the car model, E in / out, car camera; parked
  cars near the player are sleeping bodies that wake when hit (instance hidden, drawn skinned).
  Flyover 123 fps, p99 28.9 ms.
- **15** Traffic: lane graph from the roads (right-hand, inside kerbside parking, junction
  links), 20 Jolt cars round the player with pure-pursuit drivers (cruise, follow, yield at held
  junctions, crashed, recover, rejoin); `--act watch`. Flyover unchanged (123 fps).
- **16** Pedestrians: sidewalk graph (walkways, corner links, marked crossings), 40 walkers on
  the player's rig in their own paints (walk, wait at crossings, dodge, flee, knocked down, get
  up, carry on); cars stop for them. Flyover 124 fps, p99 27.9 ms.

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
Each stage is split into steps under 7 min when reached; the arrows are its rough
steps. The feel the user asked for is under "Play" in `PLAN.md`.
- **17 People** (asked after stage 16; replaces the robot): procedural humans, taller, walking
  straight with calm arms and torso; nose, ears, eyes, skin tones, hair or a hat, arms and legs
  in proportion; men and women in tracksuits, jeans and flannel, chinos, suits, dresses.
  17a rig + clips (feet planted by IK) -> 17b body, face, hair, outfits -> 17c in the game.
- **18 Bodies and guns:** pedestrians collide with cars, each other and the player; ragdolls
  for pedestrians and the player (who lies a moment, then crawls up); the pistol aims, shoots
  and hits people, cars and tyres (flat); head-on crashes kick both cars up and aside.
  18a ragdoll -> 18b pedestrian bodies -> 18c player ragdoll -> 18d shooting -> 18e crash kick.
- **19 Missions** (was 17; not yet).
- **20 Cheap trees:** as dense, crowns as coarse blobs instead of leaf cards (poorer from
  inside, plants ~10 % of today's GPU time); branches joined to the trunk.
- **21 Menu:** a crude start screen (start, seed typed or random, new game with it); Esc
  returns there (resume, new game, quit). `--no-menu` skips it; shots, flyover and `--frames`
  never show it.
