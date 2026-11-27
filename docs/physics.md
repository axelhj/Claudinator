# Physics (Jolt)

Only the 3×3 cells round the player have colliders (`play` streams them). Everything here is
pure, with Jolt and no GL, and tested.

## Colliders (`physics`, `gen/colliders`)
- **Ground:** the LOD 0 terrain and road triangles themselves, not a heightfield. Feet sit on
  what is drawn, kerbs included.
- **Buildings:** one box each round the main body. Porches have no collider yet (step 37).
- **Hedges and walls:** static boxes. **Tree trunks and bushes:** static cylinders, in one
  compound body per cell.
- **Fence panels:** each cut-out panel is a 20 kg board, asleep until hit, then it falls
  loose.
  - A knocked panel is drawn skinned (bit 31 of the id) and cut out of the cell mesh where it
    stood: the 48 nearest holes (`fence.glsl`).
  - The posts stay, and so does the shadow of the baked panel.
- **Player:** a CharacterVirtual capsule (`player`).

## Cars (`vehicle`, `cars`)
- **Parked cars** in collider cells are dynamic boxes that sleep until touched. Once moved or
  driven, a car is drawn from its body through the skinned path, and its instance is scaled
  to zero.
  - Knocked cars go back to their slot when the cell's colliders drop.
  - Driven cars stay until 400 m away.
  - Ground friction is 0.8.
- **Arcade handling:**
  - Four-wheel drive. Tyre friction is 2–3× Jolt's (Jolt grips with sqrt(tyre × ground)),
    and the rear grips more than the front, so the tail stays put.
  - 0–72 km/h in 2.7 s; a 20 m turning radius at 65 km/h with 2.5° slip.
- **Stable on four wheels:**
  - The centre of mass sits 0.12 m up, below the axles.
  - Downforce grows with speed squared (0.8 g at 30 m/s), and gravity is 1.5 g stronger in
    the air.
  - The result: a full-lock turn at 140 km/h keeps four wheels down, and a hump is a hop.
- **Crash kicks** are faked: a car meeting a car or a wall at over 5 m/s gets an up, sideways
  and spin velocity, once per 0.6 s. It goes sideways by its own normal, so a head-on pair
  parts.
- **Shot tyres** go flat: a smaller wheel radius and less grip, so that corner sags.

## People
- **Ragdolls only while down:**
  - A person knocked over (by a car, a shot, or a sprinting player) becomes an 11-part
    ragdoll from the animated pose.
  - When it lies still (3 s for walkers, 2.5 s for the player), the animator takes the pose
    and plays getting up from the back or from the front.
- **Pedestrian bodies:** kinematic capsules on their own layer, met only by the player and by
  rays. Cars knock walkers over by footprint (over 3 m/s), not by contact.
- **No wheel contact:** wheels never meet people or limbs, because cars would climb them.
- **Shots are rays from the camera**, not from the gun: the crosshair is what hits.

## On purpose
- **No stiff anti-roll bars:** they made the car unstable.
- **A car never stops dead on a person:** pedestrians are not solid to cars (see above).

## History
- **11:** Jolt and the player.
- **14:** driving.
- **18:** ragdolls, shots, crash kicks.
- **24:** grip, loose fences, solid hedges and trunks.
- **25:** cars stay on four wheels.
