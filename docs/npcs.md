# Traffic and pedestrians

Both live only near the player. None exist in fly mode.

## Traffic (`traffic/*`)
- **Lane graph:** built from the roads, driving on the right. Lanes run inside kerbside
  parking, and links join them at junctions. Dead ends turn round.
- **Cars:** up to 20, and every one is a Jolt vehicle, so crashes are physical.
  - They spawn 70–200 m away on lanes over loaded colliders.
  - They are removed past 260 m, or when wrecked out of the way.
- **Drivers:** pure pursuit with a state machine: cruise, follow, yield, crashed, recover and
  rejoin.
  - They sense along their route, not along a straight ray, so bends work.
  - They see traffic, the player, driven and knocked cars, and pedestrians (cars stop for
    them).
- **Junctions:** held first come, first served, with 6 s of patience so nothing deadlocks.
- **Hit cars** react physically, then carry on where they were going.

## Pedestrians (`crowd/*`)
- **Sidewalk graph:** walkways on the sidewalks, links round corners and marked crossings.
- **Walkers:** 40 of them.
  - They stand on the colliders by a ray down.
  - Each has its own Animator and one of the people variants ([people.md](people.md)).
- **What they do:**
  - Walk, wait at crossings (12 s patience), and mostly turn corners rather than cross.
  - Dodge, flee threats, get knocked down, get up and carry on.
- **Bodies:** a kinematic capsule on its own layer ([physics.md](physics.md)). People shove
  each other aside by steering, not by physics.

## History
- **15:** traffic.
- **16:** pedestrians.
- **17:** procedural people.
- **18:** capsules, ragdolls, threats.
