# Roadmap

Known issues and the next steps, and nothing else. When a step is done, its entry is deleted
and its article is updated (index: [README.md](README.md)). Lettered parts are steps of their
own, each at least about 11 min of work.

## Known issues
- **Look:**
  - Ocean swells streak at grazing angles.
  - Asphalt looks navy in sun.
  - Green crop rows look like striped lawn.
  - Some cliff bands look stepped.
  - Distant glass towers show per-pane noise.
  - Dark vertical slabs stand on the far horizon (seed 42, view `city`, top left): cliffs or a
    far-tile fault.
- **Layout:**
  - Office neighbourhoods grow few streets.
  - A few downtown offices stand on lots under 9 m across (seed 42 cell 0, 0; seed 7).
- **Performance:** cell meshes could use early depth tests (as trees do), but their fences
  discard and would need their own draw. The flyover reads 57-58 fps since step 63 even
  with each of 62b-64a's additions switched off (66 at 62a): the machine's clocks, it seems;
  measure again when idle.
- **Play:** sign posts have no colliders (cars pass through them).

## Next
In this order; feedback after the last step.

- **68 People up close** (within about 15 m, by cost):
  - 68a **Detailed bodies:** a smooth high-poly body and face in place of the boxy one.
  - 68b **Skin and cloth:** skin a little shiny (sebum) and slightly translucent (light
    wrapping into it), not perfectly smooth; clothes with faked creases and a weave.
- **69 Street life** (decorative):
  - 69a **Storefronts and carports:** some buildings get shop fronts (big windows, a sign, an
    awning) on their street side; some houses a carport.
  - 69b **Benches** along city sidewalks and in parks and squares.
- **70 Landscape:**
  - 70a **Hills and old trees:** the flat land gets more hills, mostly smooth, and now and
    then an ancient, very tall tree.
  - 70b **Twistier roads:** country roads and highways wind more; a city may take in hills,
    its roads twisting up them; neighbouring cities may grow into one metropolis.

Next not as of yet planned roadmap. Can be included in current turn:
- **71 Highway steering:** from about 40 mph (18 m/s) a car steers very lightly until the key
  has been held for half a second, then fully, so small corrections at speed stay small.
- **72 Various adjustments:** The small branching trees often get **very** wide without
  growing very tall. They often intersect highways at slopes or bridges. Roads running along
  a slop (constant elevation road) can get anchored such that the road is covered by terrain.
  It is not usual, but should be fixed or ameliorated. The helicopter takes a long time to
  reach the ground after setting the collective and the engine to lowest power. The plane
  can be turned at very high speed without changing direction (high speed can be reached
  by losing altitude which is realistic). Plane and heli should not tend to return to a
  normal forward-facing direction if letting go of the controls.
- **73: The compass widget map:** It was not included before, but a small section of the map
  should be continuously updated in the left hand bottom widget on screen to orient the
  player. It zooms out a lot while flying a plane.
- **74 Lighting:** The day is very bright, and lighting is not very deep, dynamic or varied.
  Larger/sider clouds and more ranges of colors for ground, trees and lessened saturation,
  like a filter, could set a more deep and moody atmosphere. Think film, grain, moods/atmosphere
  and deep saturated colors on objects above cheerful colors. The desaturation is about
  the sky and foliage.
- **75 Port/harbor with a small sailboat shipyard; commercial freight ships and a terminal**:
  One kind is with containers and large ships, can be static meshes. The other is with
  small sailboats and a motorboat. On the land, there are special buildings near the dock and boardwalk. Sailboats are placed on land on special boat-stands.
- ** 76 Driveable car-parks**
- ** 77 Gun system and health: ** The player character and few pedestrians (some have handguns, few have larger guns) are armed. The player can use knife, machine gun (compact and large), shotgun, rocket launcher, flame throwser and the minigun. If the player loses health the screen is toned down and he is returned to a nearby town plaza or a clinic.
- ** 77 Interiors: ** Most or all buildings have realistic interiors with stairs/elevators/halls and rooms and limited furniture (tables, a kitchen stove, a bed).
