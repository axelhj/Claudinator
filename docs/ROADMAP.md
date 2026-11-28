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
  - The canopy shell reads as lumps from low angles.
- **Layout:** office neighbourhoods grow few streets.
- **Performance:** cell meshes could use early depth tests (as trees do), but their fences
  discard and would need their own draw.

## Next
Playtest after step 59 (seed 42), grouped. In this order; feedback after the last step.

- **60 Quick fixes:**
  - 60a **Smoke and clouds:** smoke is drawn in front of clouds; the cloud dither and
    dottiness seen up close are back.
  - 60b **Cars and people:** pedestrians walk through cars (slow and parked cars should block
    and shove them); parked and traffic cars may spawn in a tree (then they are left out).
- **53 A bigger world** (continued):
  - 53j **Many villages:** about 45 villages on the mainland and 10 on the second island;
    village streets narrower than the suburbs' and downtown's. Highways link the towns and
    cities; a village hangs off the nearest by a two-lane country road (assumed: 45 highways
    would web the land).
  - 53k **More cities:** two more downtowns on the mainland and two on the second island, each
    with high-rises (lower than the home town's) and neighbourhoods round them.
  - 53e **The big bridge:** the highway crosses the strait on a long bridge (a tall
    cable-stayed main span with approach viaducts), drivable, with traffic, and on the map.
- **57 Shadows:**
  - 57a **LOD switch shadows:** buildings still flash a dark shadow briefly as their LOD
    switches while flying (shorter than before the shadow slack).
  - 57b **Tree shadows:** tree shadows pop in quite near; cast them further out.
- **61 Driving:**
  - 61a **Tyres:** grip that peaks and falls off with slip (sliding grips less than rolling,
    so a handbrake slide takes time to catch), the front saturating first at speed
    (understeer), a light rear under power through a turn; a car landing sideways skids. No
    roll-over block (a real centre of mass, little downforce); I gives an upset car one strong
    push to turn it back over.
  - 61b **Car cameras and jacking:** 5 roadside cinematic, 6 first person, 7 behind
    (default), 8 an action camera at the side. E pulls a driver out of any traffic car slower
    than about 8 m/s.
- **62 Cars that flow:**
  - 62a **Bodies:** rounded roofs, corners and sides from more polygons and smooth normals,
    wheel arches with flares and liners; low-metallic paint with a clear-coat sheen in the sun.
    Models: a sports coupe, a family sedan (and the taxi), an SUV, a utility van, a small box
    van with colourful sides and chrome trim round the box.
  - 62b **Lights and plates:** head- and taillights (glowing at night), registration plates
    drawn like small road signs.
- **63 Houses:**
  - 63a **Softer edges:** corner boards along house edges and trim, a rougher matte finish.
  - 63b **Sheen:** glass towers and corrugated steel show the sun's highlight.
- **64 Roads:**
  - 64a **Traffic signs:** at sparse intervals and at some junctions, white with a black
    border on shiny metal posts, each a random symbol or a very short text.
- **65 Night:** a 7 min day and a 2 min night: the sun sets, light and sky dim, car lights
  and windows show. No full night lighting.
- **66 Flying:**
  - 66a **Airfields:** an airstrip well out from the larger cities with a big barn-style
    hangar and a Cessna-size plane or a business jet in it; a distant air force base with a
    fighter. On the map.
  - 66b **Planes:** W/S throttle, A/D roll, up/down arrows pitch, left/right arrows rudder,
    Q the landing gear, Space wheel brakes and airbrake; lift from speed (off at about 250
    km/h); top speed 350 km/h (Cessna), 900 (jet), Mach 2.5 (fighter).
  - 66c **News helicopter:** on a small building's roof (a fixed place in the home town); E
    at its door takes you up to the pad. 240 km/h top speed.
- **67 Railway:**
  - 67a **Track:** a loop round the mainland near the coast, inland where the coast is hilly
    or to pass the cities; graded, on banks and bridges, crossing roads.
  - 67b **Trains:** stations (a building and a platform with a track each side); a high-speed
    train every minute or so, stopping 15 s; E boards it; a faint sound close by.
- **68 People up close** (within about 15 m, by cost):
  - 68a **Detailed bodies:** a smooth high-poly body and face in place of the boxy one.
  - 68b **Skin and cloth:** skin a little shiny (sebum) and slightly translucent (light
    wrapping into it), not perfectly smooth; clothes with faked creases and a weave.
