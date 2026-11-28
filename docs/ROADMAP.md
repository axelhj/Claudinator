# Roadmap

Known issues and the next steps, and nothing else. When a step is done, its entry is deleted
and its article is updated (index: [README.md](README.md)). Lettered parts are steps of their
own, each at least about 11 min of work.

## Known issues
- **Roads:** a hairline crack runs across the carriageway from some kerb corners downtown
  (`--view sidewalk --play`).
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
Playtest after step 45 (seed 42), grouped. Quick fixes first, the bigger world last.

- **46 Missions in play:**
  - 46a **Offered missions and Tab:** each series offers one mission at a time (its first
    open one). Only offered starts get a giver and a marker; with no run on, the marker is a
    short glow over the giver, not a beacon up to the sky. While a run is on, Tab from flying
    goes back to the player where they are (no new spawn), so a run can't be skipped by
    flying. Tests: one offered start per series.
  - 46b **Map:** M opens a full-screen map of the island (water, land, roads, the highway
    and its viaduct in orange) with the player, the offered starts in series colours and a
    run's next point. Pan with the mouse, zoom with the wheel.
- **47 Sound fixes:** footsteps become a soft, low thud (a padded heel and a scuff) when a
  foot plants on the ground (the animator's foot contacts, the player standing), not by
  distance walked; the old step sound (a pan-like knock) becomes the fence hit. Engines lose
  the hiss under them, keeping the firing pulses and a low rumble under load.
- **48 Roads and bushes:**
  - 48a **Wide T-junction gap:** a small gap in the middle of the crossbar where wide roads
    meet. Find it on seed 42 (scan the carriageway at junctions of wide roads), close it, and
    test.
  - 48b **Soft bushes:** cars no longer stop dead at bushes. Each bush near a moving car
    becomes a soft ball on a very soft spring anchored to the ground: a car pushes it aside
    and slows a little, and the bush is drawn leaning with the ball, then springs back.
- **49 Player jump:** a jump is a slow stride in the air, a lunge, not a two-footed hop. The
  take-off leg pushes off and the other swings forward; the pose follows the vertical speed
  through the rise, the top and the fall, landing on the front foot.
- **50 Driving:**
  - 50a **Handbrake and locking brakes:** Space locks the rear wheels (a strong rear-only
    brake and less rear side grip while held), so handbrake turns work. Braking hard for over
    about 2 s locks the wheels more and more (less grip): understeer when turning under
    braking, slight oversteer at 45 m/s and over.
  - 50b **Roll-overs:** a kerb hit sideways at speed, or a crash, can roll a car (a higher
    centre of mass, softer anti-roll, kerbs that the wheels strike). Tested: a fast sideways
    kerb hit rolls it, normal cornering does not.
  - 50c **Smoke and fire:** a particle system (camera-facing quads, soft, lit by the sun,
    drawn after the opaque scene). A crash at over 30 m/s makes the car smoke; after a while
    it catches fire.
  - 50d **Explosion:** the burning car explodes (a flash, a fireball, a thump, the car
    thrown up and left a burnt dark shell). The player respawns at the start of the run, and
    the run is failed ("the car blew up").
- **51 Towns:**
  - 51a **Small centres:** a few larger neighbourhoods get a small city centre, on a smaller
    scale than downtown: a loose grid of short streets with three-to-six-storey buildings on
    paved ground.
  - 51b **Squares and crowds:** civic squares sit in the town, with a road on every side of
    the square and the civic building facing it (in the small centres and the
    neighbourhoods). How many pedestrians walk depends on where: many downtown and in the
    small centres, a few in residential streets, hardly any in the country.
- **52 Ground at a distance:** seen from a few metres up, grass and bare ground keep a
  distinct texture out to 100 m instead of averaging to flat colour: several scales of detail
  whose contrast is kept up in the distance, and a coarse variation over tens of metres.
- **53 A bigger world** (10 times wider each way; parts may split further once measured):
  - 53a **Scale:** the world and the island 10 times wider each way, its mountains, coast and
    countryside to match; the town keeps its size. The plan stays fast to build (tests).
  - 53b **Far ground:** distant terrain in merged cells (coarser LODs over larger areas), so
    the horizon is far away without many more draws; fog and the far plane to match.
  - 53c **More towns:** the countryside gets several smaller towns and villages, linked to
    the town by highways and to each other by arterials; missions stay round the town.
  - 53d **Second island:** another island across a strait, with towns and countryside of its
    own.
  - 53e **The big bridge:** the highway crosses the strait on a long bridge (a tall
    cable-stayed main span with approach viaducts), drivable, with traffic, and on the map.
