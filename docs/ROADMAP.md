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
Playtest after step 59 (seed 42), grouped. In this order; feedback after the last step.

- **66 Flying:**
  - 66b **Planes:** a Cessna-size plane or a business jet in the airstrip's hangar, a fighter
    on the air force base's apron (`gen::hangarOf`); E takes one. W/S throttle, left/right arrows roll, up/down arrows pitch, a/d arrows rudder,
    Q the landing gear, Space wheel brakes and airbrake; lift from speed (off at about 250
    km/h); top speed 350 km/h (Cessna), 900 (jet), Mach 2.5 (fighter).
  - 66c **News helicopter:** on a small building's roof (a fixed place in the home town); E
    at its door takes you up to the pad. 240 km/h top speed.
- **67 Railway:**
  - 67a **Track:** a loop round the mainland near the coast, inland where the coast is hilly
    or to pass the cities; graded, on banks and bridges, crossing roads.
  - 67b **Trains:** stations (a building by the track and a platform at each side); a high-speed
    train every minute or so, stopping 15 s; E boards it; a faint sound close by.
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
