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
- **17** People: procedural human rig and clips (IK-planted feet, upright, calm arms), bodies
  with faces, skin tones, hair or hats, men and women in tracksuits, flannel and jeans, polos,
  blazers, dresses (24 variants, `--lineup`); the robot and cgltf are gone. Flyover 140 fps,
  p99 25.8 ms.
- **18** Bodies and guns: Jolt ragdolls (11 parts) for pedestrians and the player when hit by
  a car, shot or (walkers) run down by a sprinter; getting up from the back or crawling up from
  the front; pedestrian capsules the player bumps, walkers shove each other aside; left click
  fires along the crosshair (people, cars, flat tyres); crash kicks throw cars up and apart even
  head-on; `--act shoot / knock`. Flyover 140 fps, p99 25.1 ms.
- **20** Cheap trees: crowns of opaque lumpy blobs (one coarse blob far, a cone for pines),
  drawn with early depth tests (`pbr_solid.frag`), bark knots close the branch joints; palms
  keep billboards, live oaks lost their moss. Plants 0.52 ms avg / 5.3 ms p99 (was 1.41 /
  18.7, ~9 % of the frame); flyover 173 fps, p99 12.2 ms.
- **21** Menu: a crude ImGui start screen over the town (start, seed typed or random, new game
  rebuilds world, people and renderer), Esc opens it (resume, new game, quit); `--no-menu`,
  shots, flyover and `--frames` skip it. Lanes no longer go NaN on repeated road points (seeds
  1, 7, 99 crashed). Flyover 172 fps, p99 12.3 ms.
- **22** Leafy trees again: leaf cards on the surface of darker, knobblier crown blobs (each
  mesh split into an opaque part with early depth tests and a cut-out part), far trees as five
  intersecting blobs, Spanish moss back, bushes the same with twigs inside; right click toggles
  aiming. Plants 0.73 ms avg / 8.6 ms p99; flyover 165 fps, p99 14.8 ms. Amended after 24:
  near crowns are leaf-textured see-through shells (tiled cut-out leaves, needles on pines)
  round a small dark core, half the cards. Plants 0.81 ms avg / 10.2 ms p99; flyover 143 fps.
- **23** Sky: clouds marched in their own pass after the sea, rays clipped to the layer and the
  scene's depth, so the camera flies into and above them (views `sky`, `clouds-in`,
  `clouds-above`); small low puffs and big towering clouds, some grey (coverage map gains
  darkness and height); far plane grows with height, sea quad 50 km. Clouds 0.99 ms (sky was
  0.44); flyover 146 fps, p99 15.5 ms.
- **24** Driving: four-wheel drive, grippier tyres (rear more), steering kept at speed (0-72
  km/h 6.4 -> 2.7 s; a 23 -> 20 m turning circle radius at speed with 2.5 deg slip instead of 9); the follow
  camera's cast hits other cars and stays over the driven car's roof; fence panels are loose
  boards a car knocks over (drawn skinned, holes cut in the fence), hedges and walls, trunks
  and bushes solid; Tab back to play loads the colliders where the camera is and puts the
  player there (out of the car).
- **25** Fixes: cut-out plants get a depth pre-pass and are shaded once per pixel, the leaf
  patterns baked into a texture array (near trees 6-8 -> 1-2 ms; flyover plants p99 10.2 ->
  3.4 ms); cars stay on four wheels (centre of mass below the axles, downforce, more gravity
  in the air: full lock at 140 km/h rolled 60 deg on two wheels, now under 1 deg; a hump
  flew them 0.5 s, now hops under 0.25 s); clouds march short steps inside a cloud (no coarse
  grain up close; +0.1 ms). Flyover 150 fps, p99 12.8 ms.
- **26** Trees as before step 20 (a dark leaf mass under leaf cards) out to 120 m again (was
  45), now with the baked leaves and the pre-pass; far trees are coarse see-through leaf
  shells round dark cores instead of opaque blobs. Plants 1.6 ms avg / 6.5 ms p99 (was 0.5 /
  3.4; before step 20 1.4 / 18.7); hillside forest 4.4 -> 9.9 ms; flyover 120 fps, p99 14.4 ms.
- **27** Follow camera: the focus moves with the player before springing, and the lead is
  capped at 2 m (at 46 m/s a 16 m lead put the camera ahead of the car).
- **28** Near crowns: the dark opaque inner lumps (balls seen from below) are inner
  see-through leaf shells (needle shells on pines, bushes too). Plants about the same cost.
- **29** Clouds at half resolution with a depth-aware composite (`cloud_pass`, `cloud_up.frag`):
  inside a cloud 4.2 -> 1.6 ms, from the ground 1.3 -> 0.6 ms.
- **30** Leaf bake at 1024 (was 512): sharper leaves within a metre or two (no closer plant
  LOD exists; the leaf texture is what blurs up close). Same cost, +35 MB.
- **31** Tree crowns keep 0.5 m off every building (the cell's and its neighbours'): a tree
  that would reach a wall shrinks, under 0.45 scale it goes; trees vary 0.7-1.15 (was
  0.85-1.2). Seed 42 test cells: 219 trees, 68 under 0.6 scale.
- **32** More fences: every residential and industrial plot is fenced, built or empty (not on
  the beach); 8 % of front yards open (was 20 %). Test cells: 1401 -> 2088 panels.
- **33** Downtown ground paved with 4 m concrete slabs (out to 40 m from a street); the plaza
  and 7 % of downtown plots are parks (25 on seed 42): trees, bushes, a hedge with paths in.
- **34** Roads: cul-de-sac bulbs and joint discs follow the ground in rings (were flat plates
  standing over slopes); outer road edges slope down to the ground in a 1.6 m grass bank
  (terrain material, paved downtown) instead of a vertical wall; dead ends whose bulb would
  reach another road join it (or end sooner): 125 of 422 bulbs on seed 42 sat on or by a road.
- **35** Farm tracks (`town::Track`, `tracks.cpp`): every farmstead (28 on seed 42, on average
  340 m from a road) gets a dirt track: out of the yard, along field edges, to where it first
  meets a road (or straight on where that route would cross built land). Two draped wheel ruts
  (one strip on coarse LODs); crop fields it crosses stay grass, forest keeps off it, roadside
  fences open for it. Shared terrain draping (`drape` in `field_mesh.cpp`); `farm` view; on the map.
- **36** Porches: posts at the corners and either side of the steps (never in front of them),
  long spans split evenly; front and side rails with balusters; base and cap on each post; a
  beam, a ceiling and a shingled lean-to roof under the main eaves (was a flat slab); the deck
  sits flush with the door, which now has a 3 cm threshold (its recess floor lay in the
  foundation's top face and flickered). `porch` view.

## Known issues
- Cell meshes would gain from early depth tests too (as trees did), but fences in them
  discard; they'd need their own draw.
- Ocean swells streak at grazing angles; asphalt looks navy in sun; green crop rows look like
  striped lawn; some cliff bands still look stepped; distant glass towers show per-pane noise;
  the canopy shell reads as lumps from low angles; office neighbourhoods grow few streets.
- Not yet in a step (user, after stage 9):
  - Roads: sidewalks have gaps at some edges, and at some T-junctions a sidewalk runs across
    the joining street's mouth; ~10 cm gaps between road pieces' sides (now mostly under banks).

## Next
Each stage is split into steps under 7 min when reached; the arrows are its rough
steps. The feel the user asked for is under "Play" in `PLAN.md`.
- **19 Missions** (was 17; not yet).
