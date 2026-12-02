# Gameplay

The game on top of the world: the player, physics, people and the traffic and pedestrians
round the player. What it should feel like is in [README](README.md#what-the-user-wants);
missions are planned in [ROADMAP](ROADMAP.md). Controls are in `CLAUDE.md`.

## Player

### Player and camera
- **Player:** a CharacterVirtual capsule ([physics](#physics)) with the procedural
  human's animator ([people](#people)): idle, walk and run blended by speed, jump, fall
  and land, plus an aim layer on the right arm.
- **Follow camera** (`follow_camera`), on springs:
  - It orbits, swings behind the direction of travel after a moment, and aims a little ahead
    of and above the player.
  - It re-centres when the player stands still.
  - The focus moves with the player before the spring, and the lead is capped at 2 m, so it
    never overtakes a fast car.
  - A sphere cast keeps it out of walls and other cars. In a car it may not look up past
    level, so it stays over the roof.
- **Vehicle cameras** (`car_camera`, `Play::vehicleCamera`, tested), keys 5–8, one choice
  kept for every vehicle (cars, planes, the helicopter, trains); 7 is each one's own chase
  camera (the default):
  - 5 roadside: a point 7 m beside the vehicle's way, 14 m plus 1.6 s of travel ahead,
    watching it go by; 35 m past it (or 80 m off) a new one. A cast keeps it out of walls.
  - 6 first person: the driver's eyes (a car's `gen::carEye` in its driver's seat on the left,
    a craft's `CraftSpec::eye` in its cockpit, a train's
    cab at the front of the leading car); the mouse looks round, easing back a second after.
    On foot, 6 is first person too: the camera at the eyes (1.62 m), the body hidden and
    facing the view, the mouse alone turning it (`FollowCamera::manual`: no swing behind
    the travel); 7 and 8 select third-person cameras.
  - 8 side: fixed beside the left flank, looking along the vehicle.
  - `--act roadside / cockpit / side` drives off seen from them.
- **Tab back to play** loads the colliders where the camera is and puts the player there,
  out of any car. While a run is on it goes back to the player where they were instead, so
  flying can't skip a run.

### Weapons

On foot, use 1–5 for melee, handguns, automatic weapons, shotguns and special
weapons. Press the category again to switch between owned weapons in it, or
scroll through owned weapons with the wheel. The HUD shows the selection and
its remaining ammo for two seconds. F draws or holsters, right click toggles
aim and left click fires or swings. Hold left click for automatic weapons.

You start with a knife and pistol. Walk over weapons at town squares to pick
them up or replenish ammo. The heavier shotguns and automatic long gun
(the HUD calls it Machine gun) are available at the starting plaza. The
military-grade rocket launcher, flamethrower and minigun are at military
airfields. Heavy and military-grade weapons use a lower stance. The minigun
winds up before firing. Rockets fly to an impact and explode, while flame
sets nearby targets alight. The knife uses a short close-range swing.

### Health and respawn

The health bar tracks damage from shots, impacts, hard landings, fire and explosions.
Below 40% health, colour fades and the edges darken. Death ends the active
mission and fades the screen out while the nearest plaza loads. The player
returns there with full health and keeps their inventory.

### Hostile pedestrians

A seeded minority carry handguns, with compact automatics less common. Gunfire,
a nearby crash involving the player, or aim held on an armed pedestrian can
provoke them. They draw, pursue and fire with spread. Walls block shots.
An armed pedestrian can take a nearby slow car when the player is driving and
use the car chase steering. Pursuers drop the chase after falling far behind.

### Entering buildings

Walk toward a front door or press E at the threshold. Houses, shopfronts,
offices and towers with regular façades can open. The active building uses
walkable floors at its exterior storey heights and an indoor lighting model.
Walk back through the door to close it. Use 6 for an eye-level view indoors.

Houses have a hall, bedrooms, a kitchen and a living area. Shops have a sales
floor and stockroom. Offices and towers group desks around a circulation core.
Homes have wood floors. Commercial buildings use wood, tile or concrete, picked
by the building seed.
Stairs connect the storeys. In towers, press E at the elevator panel, type a floor
number and press Enter. Floor 1 is the ground floor. The current floor and its
neighbours get their room detail as you move.

Some larger offices and towers have a two-storey atrium with one partial floor.
Selected taller towers have a three-storey atrium with two partial floors. You can
see the town through interior window openings. The window collision still blocks
the player. From the street, the building keeps its exterior window shading.

### Menu and new game
- **Start screen:** Start opens the starting town. The megacity, mainland and
  airports are part of the same world on every seed.
- **Esc menu:** resume, new game or quit. A new game rebuilds the world, the people and the
  renderer.
- **Skipping it:** `--no-menu`, shots, `--flyover` and `--frames` never show it.
- **The start:** a new game (or `--play` without `--view`) puts the player on the sidewalk
  nearest the plaza, facing along it (`Play::onSidewalk`, tested).
- **Loading:** the town (`Game`: plan, people, physics, missions) builds on a worker while the
  renderer compiles and bakes; meanwhile the window shows "Building the town..." and keeps
  answering (moved, closed), at start and for a new game. About 5.5 s to the first frame.
- **Text:** the UI font is Segoe UI at 20 px times the display scale (ImGui's own font scaled
  to it elsewhere), so all text is larger. A tiny frame rate and frame time (30-frame mean)
  sits in the top right corner; shots leave it out. The old debug panel is gone (LOD tints
  and feature switches stay as flags: `--lod-tint`, `--off`).

## Physics

The free camera, walking positions and Jolt world coordinates carry double-precision
positions. Camera and actor rendering use a nearby cell origin for transforms.

Only the 3×3 cells round the player have colliders (`play` streams them). Everything here is
pure, with Jolt and no GL, and tested.

### Colliders (`physics`, `gen/colliders`)
- **Ground:** the LOD 0 terrain and road triangles themselves, not a heightfield. Feet sit on
  what is drawn, kerbs included.
- **Buildings:** one box each round the main body. Porches get boxes for the deck, steps,
  posts and rails, after all the bodies.
- **Hedges and walls:** static boxes. **Tree trunks:** static cylinders, in one compound
  body per cell.
- **Bushes** (`bushes`, pure, tested): no bodies. Each is a soft ball (its radius) on a very
  soft spring from its base. Moving cars (driven, knocked, traffic) and the player, as boxes,
  push the ball out of their way; once free it springs back in about 1.7 s, wobbling. A car
  running into one at over 3 m/s loses 5 % of its speed (1.2 m/s at most), once a hit. The
  eight nearest bent bushes are drawn leaning with their ball (`bend.glsl`).
- **Fence panels:** each cut-out panel is a 20 kg board, asleep until hit, then it falls
  loose.
  - A knocked panel is drawn skinned (bit 31 of the id) and cut out of the cell mesh where it
    stood: the 48 nearest holes (`fence.glsl`).
  - The posts stay, and so does the shadow of the baked panel.
- **Player:** a CharacterVirtual capsule (`player`).

### Cars (`vehicle`, `cars`)
- **Parked cars** in collider cells are dynamic boxes that sleep until touched. Once moved or
  driven, a car is drawn from its body through the skinned path, and its instance is scaled
  to zero.
  - None stands where a tree's trunk is (`dropCarsInTrees`, in `plantCell`; the colliders
    keep the cars drawn; tested).
  - Knocked cars go back to their slot when the cell's colliders drop.
  - Driven cars stay until 400 m away.
  - Ground friction is 0.8.
- **Getting in and out:** E starts a walk around the car to the driver's door, then opens it,
  steps over the sill and shuts it. A taken traffic car brakes first and its driver is pulled out
  and walks off. E while driving brakes and reverses the sequence. Each driver sits with both
  hands following the steering-wheel rim. The seated pose fits the driver's hair and head
  under the car's headliner. The cockpit camera hides the player's body.
- **Handling** (`vehicle.cpp`, tested):
  - Four-wheel drive. Jolt grips with sqrt(tyre × ground); the tyres give about 1.1 g of side
    grip at their peak (5° of slip), falling to about 0.75 of it past 30°, so a slide grips
    far less than rolling and takes time to catch. Along: 1.2 at the peak, 0.9 spinning.
  - Speed takes up to a third of the front's grip (understeer at speed: full lock at 73 km/h
    runs a 49 m circle); power through a turn up to a third of the rear's (the tail steps out).
  - Keyboard steering (`DriveInput::keys`; traffic's analogue steering is untouched) eases in
    15 % quicker than before, and its lock narrows with speed so a quick turn keeps the front
    near its peak slip (about 18° at 40 km/h, 12° at 58, 6.6° at 90; a 17 m circle at 46 km/h,
    0.5 g within 0.2 s). Held 0.5 s, the lock opens to the full range at any speed within
    0.25 s more, easing in (`keyLimit`), so a held key turns hard at highway speed (4× the
    heading change in the second half second at 90 km/h); in town the full lock slides the
    front past its peak and pushes wider (23 m at 46 km/h, 40 m at 61).
  - At highway speed (`keyGain`, fading in from 70 km/h to 83 km/h) a key steers slightly
    (8 %) for 0.1 s, then turns in faster and faster, full at 0.5 s. A key pressed the other
    way within 0.5 s of the last steers fully at once (counter-steering).
  - Space is the handbrake: it brakes the rear wheels and takes 85 % of their side grip, so
    the tail swings out (52° in a second of full lock from 16 m/s against 26°). Braking hard
    for over 2 s locks the wheels more and more: side grip falls to 45 % at the front and from
    about 40 m/s to 20 % at the rear; letting go grips again (`Vehicle::grip`).
  - 0–72 km/h in 2.5 s.
- **A real car's balance:** the centre of mass is 0.45 m up and downforce small (0.2 g at
  30 m/s; at 0.3 the compressed springs threw cars higher off a hump); gravity is 1.5 g
  stronger in the air. A full-lock turn at 160 km/h, and a held-key slalom at 150 km/h, keep
  four wheels down on level ground (it would take 1.6 g to lift two), and a hump is a hop.
  Tried and dropped (tested): stiff anti-roll bars rolled the SUV and vans over in a
  full-lock turn; lighter damping (0.5) launched a coupe off the hump. Rolls in play come
  from the road: a kerb or bank struck sliding sideways trips the car (on purpose).
- **Speedometer:** km/h of whatever carries the player (car, plane, train, or on foot) at the
  top right, left of the frame rate (`drawFps`); shown in shots too.
- **Crash kicks** are faked: a car meeting a car or a wall at over 5 m/s gets an up, sideways
  and spin velocity, once per 0.6 s. It goes sideways by its own normal, so a head-on pair
  parts. Over 12 m/s it also rolls away from the blow, enough to roll it over when hard.
- **Roll-overs:** no roll limit. The wheels are rays and ride up onto kerbs, so a kerb
  struck sideways (a wheel on the side it slides towards jolted up, over 4 m/s across) trips
  the car: a roll spin about its long axis, more the faster. Sliding tyres grip, so a slide
  begun at 14 m/s rolls it onto its side or roof, at 12.5 m/s it tips and drops back
  (tested). A car landing sideways (0.3 s after touching down) does not trip: it skids.
  I gives an upset car (on its side or roof, under 5 m/s) one hop and roll back onto its
  wheels (`Vehicle::flip`, tested).
- **Shot tyres** go flat: a smaller wheel radius (0.62) and less grip, so that corner sags;
  the tyre is drawn squashed onto the road ([rendering](rendering.md)).

### Planes and the helicopter (`aircraft`, `planes`, `gen/aircraft`; views `pilot`, `newsroof`, `--act fly`)
- **At the airfields** ([environment](environment.md)): civilian strips have a Cessna-size
  plane in the hangar, with a business jet at one designated strip. Use the
  `business-jet` view with `--play` to arrive at its hangar opening. Each military base
  has a fighter on the apron. The aircraft face the runway. A plane is there while the
  player is within 1.5 km, gone 4 km away (then the
  airfield has its own back), once the colliders under it are in. E by the door gets in; E
  on the ground gets out. The news helicopter stands on the news station's roof
  ([environment](environment.md)); E by the station's front door takes the player up to the
  roof, E by the roof hut down again.
- At idle the plane slows in the air and brakes on the wheels. Hold S after reaching
  idle to request 10% reverse thrust while moving slowly on the ground. The rudder
  steers on the runway and builds sideslip in flight. A ground roll controller keeps
  moderate-speed turns upright.
- The helicopter HUD shows collective. Holding S at minimum collective reduces
  forward speed and commands descent. The descent governor tapers the sink rate
  near the surface and settles the skids.
- **Controls:** W / S move the throttle lever, the up / down arrows pitch (up: nose down),
  left / right roll, A / D the rudder (and the nose wheel), Space brakes (the airbrake in
  the air), Q the gear (only off the ground). Top speeds 350 km/h (Cessna), 900 (jet),
  Mach 2.5 (fighter); off the ground at about 240–300 km/h after 160–460 m (tested). The HUD
  shows speed, height, throttle and gear.
- **Flight model** (`phys::Aircraft`, arcade): a Jolt body (fuselage and wing boxes, the
  centre of mass between the wheels) with lift from speed² × angle of attack (stall past
  about 17°, capped at 3.5–9 g), drag that balances full thrust at top speed, and a keel
  against sideslip. The keys command turn rates, their authority growing with speed, the
  pitch no faster than the lift can turn the path (1.3 × max g / speed) and the rudder less
  (0.4 ×), so at speed the nose can't swing round off the course (tested: in a hard pull at
  top speed nose and path stay within 20° on the Cessna, 7° and 2° on the jets); attitude
  holds when let go (no wing levelling), the nose weathervanes and drops near the stall. On the wheels it only pitches, gently.
- **Helicopter** (same keys): the rotor spools up over 3 s once someone is in. W / S climb at up
  to 8 m/s or sink at up to 16 m/s, height held when let go; the arrows tilt it at up to
  40°/s, to about 29° at most, and let go it holds the tilt it has (no return to a hover: the
  pilot brakes); A / D turn it. Drag balances full tilt at 240 km/h (tested: climbs, holds
  its height, 236 km/h level, flies on when let go, braked to a hover, sinks at 16 m/s,
  lands). Skids grip the ground; HUD throttle is the rotor's spool.
- **Gear:** three springs cast straight down onto the higher of the static colliders, the
  island's ground and the sea, so a plane lands where colliders have not streamed in;
  colliders are not asked for at all over 150 m up, and the game runs on while a plane
  outruns them. Side grip, rolling drag, brakes on the mains, steering on the nose wheel.
- **Crashes:** losing over 15 m/s in a step (something hit), the gear bottoming out sinking
  over 6 m/s, or the nose, a wing tip or the belly touching the ground (or sea) over 25 m/s
  (the tail may scrape). The pilot is thrown out as a ragdoll; the wreck burns, charred.
- **Camera:** behind and above, easing round after the nose; the mouse swings it, and it
  eases back.

### Trains (`trains`, `gen/train`; view `station`, `--act train`)

- High-speed sets of eight 25 m cars (white, a dark window band, a red stripe, doors, skirts,
  bogies; long-nosed end cars, the tail one turned round; pantographs on two) run both ways
  round the loop on the right-hand track, about a minute apart each way (tested).
- No simulation: one timetable per direction, the speed at each point of the line the most
  it can be under 300 km/h, the curves (0.9 m/s² sideways), 0.5 m/s² up and 0.7 m/s² down,
  and stopping 15 s at every station with the train's middle at the platforms' middle. A
  train's place is a pure function of the play clock, so they never meet (tested).
- Each car rides on two bogies 8.8 m from its middle (following curves and grades); all
  eight draw as one skinned mesh. Drawn within 3 km of the player.
- **Tickets:** E at a platform's ticket machine opens a numbered destination list. Use 1–9
  to choose and the arrow keys to see more destinations. Local trips place the player on
  the new platform. The ticket machine marks the station nearest the megacity.
  Traffic and footfall follow district density around the player. While flying over
  the megacity, M opens its overview and the compass minimap shows a 9 km radius.
- **E** by a stopped train's door (within 4 m, on its platform) boards it: the player is
  hidden and carried along, the camera behind and above the leading car (the mouse swings
  it). **E** at a stop alights onto the platform. A moving train knocks the player over.

### Boats

- The motorboat and sailboat are at the ends of the marina pontoons. E boards the nearby
  boat and steps ashore again near a dock or beach at low speed. Use the `motorboat`
  and `sailboat` views to start on their pontoons. Open the map with M and press H
  to centre it on the cargo port or marina. On the minimap, cyan diamonds mark
  nearby harbours and blue triangles mark civilian airports. Main roads stand out
  from local streets. The regional map is generated when opened.
- W and S control the motor's throttle and reverse. A and D steer, Space slows the
  boat, and S spills the sail. The sail trims itself to a fixed wind and loses drive
  into the wind. The follow camera and keys 5–8 work from either boat.
- Water lift at four points floats the Jolt hull and makes it follow the swell. Hulls
  beach on the streamed terrain. Moving boats leave foam whose spread depends on speed.

### People
- **Ragdolls only while down:**
  - A person knocked over (by a car, a shot, or a sprinting player) becomes an 11-part
    ragdoll from the animated pose.
  - When it lies still (3 s for walkers, 2.5 s for the player), the animator takes the pose
    and plays getting up from the back or from the front.
- **Pedestrian bodies:** kinematic capsules on their own layer, met only by the player and by
  rays. Cars knock walkers over by footprint (over 3 m/s), not by contact. Slower and stopped
  cars are solid to them all the same: a walker in a car's box is moved out, round the car to
  the side of their way they are on (so they walk round a car on a crossing), else out of the
  nearest face (a creeping car shoves them; `Walker::keepOutOfCars`, tested).
- **No wheel contact:** wheels never meet people or limbs, because cars would climb them.
- **Shots are rays from the camera**, not from the gun: the crosshair is what hits.

### On purpose
- **No stiff anti-roll bars:** they made the car unstable.
- **A car never stops dead on a person:** pedestrians are not solid to cars (see above).

## People

Procedural humans, with no assets (`anim/*`, `people`). Run `--lineup` to see every variant.

### How they are made
- **Rig:** 21 bones, sized by sex, height and girth; the last is the jaw. Rest rotations are
  identity, so clip rotations are about the character's own axes.
- **Clips:**
  - Authored as key poses, with the legs solved by IK: feet planted, torso upright, arms calm.
  - Clips play in place; the controller moves the body.
  - Aiming blends the Aim clip on a right-arm mask.
  - A jump is a lunge, not a two-footed hop: a crouch with the right foot back, then the
    Leap clip in the air (the left knee driving forward and up, the right leg pushing off and
    trailing, the arms against the legs). Its phase follows the vertical speed: rising, the
    top (a full stride), coming down (the front leg reaching down). It lands on the front
    foot and the rear one comes through (tested).
- **Animator:** a locomotion state machine with crossfades and lean, an aim layer, an item
  in the hand or at the hip, and a talk layer (jaw, stiff forearm gestures).
- **Bodies:**
  - Elliptic tubes blended across the joints.
  - Painted per triangle, so clothes have crisp edges.
  - Faces with nose, ears and eyes; skin tones; hair or a hat.
  - Up close (within 15 m of the camera, `Renderer::kCloseRange`) each variant draws a
    detailed body (`humanMesh(look, 3)`, 15-90k triangles, tested): every tube three times
    finer each way on a smooth curve (Catmull-Rom, binds blended), shaped by muscles (chest or
    bust, shoulder blades, buttocks, deltoids, biceps, triceps, forearms, quads, hamstrings,
    knee caps, calves; softened under cloth), normals from the surface; four fingers; the head
    three times finer with the face sculpted in (a narrow nose and its wings, brow ridge, eye
    sockets, temples, cheekbones, the jaw's angle, philtrum, mouth, chin) and round lips;
    eyeballs standing just out of shallow sockets (iris and pupil) under upper and lower lids
    with a lash line, brows as bands of hair. Hair in strands (`human_hair`): 650-800 tapered
    two-sided ribbons rooted over the scalp, layered at different lifts, combed by style (short:
    the front swept back; bob and long: parted, falling clear of the face and over the
    shoulders; ponytail and bun: drawn to the tie) over a darker shell. The torso reaches out to
    the shoulder joints and slopes to the neck; the arm's top is a deltoid dome leaning in
    under it. View `people-face` (with `--lineup`).
- **Outfits:** tracksuits, flannel and jeans, polos, blazers, dresses.
- **Variants:** 24 per seed, with 0 the player. Each is one skinned mesh. Skin weights are
  quantised to sum to exactly 255, and the matrices carry the render offset.
- **Getting up after a ragdoll:** from the back (Death played backwards) or from the front
  (GetUpFront) ([physics](#physics)).

## Missions

75 per seed in 5 colour series of 15 (`missions/*`, pure and tested): four series of crime
runs and one of taxi fares.

### The model (`missions/mission`)
- **A mission** has a start (where its giver or fare waits), a series, and points: checkpoints
  in order, or a pick-up and a drop-off (deliveries and fares). It may have a timer and a
  condition: the car driven at the pick-up kept unwrecked, or a chaser.
- **A run** goes waiting → active (accepted) → passed or failed. A point counts within 6 m.
  - It fails when the time runs out, the kept car is wrecked after the pick-up, the chaser
    catches the player, (a fare) the taxi is left for over 5 s, or the car the player is in
    blows up (then, 3.5 s later, they are put back at the run's start: `Game::blownUp`).
  - A fare gets in and out only while the player drives a taxi.

### Generation (`missions/generate`)
- **Homes:** Red and the fares live downtown; the other three series each get a neighbourhood
  with at least 1.5 km of sidewalk streets. 80 % of a series' starts lie round its home.
- **Starts** are on sidewalks, 14 m or more from junctions and 80 m from each other.
- **Points** lie on roads of the largest connected part of the network, so all can be driven
  to.
  - Crime series alternate checkpoint runs (3–6 points 150–500 m apart, more later in the
    series, 60 % timed) and deliveries (1.5–5 km: timed, a kept car, or a chaser).
  - Fares run 0.8–3 km against the meter. Later missions get less slack.
- `--map` marks every start in its series colour.

### In play (`missions/director`, `markers`, `hud`)
- **The director** (one per game, in `game.hpp`) holds the missions, the progress and the run
  in play. Passing a run saves it; the last one awards the trophy.
- **On offer:** each crime series offers one mission at a time, its first open one
  (`Director::offer`, tested); a mission passed moves the offer on. `--mission N` can start
  any open one.
- **In the world:** a short glow over each offered crime start within 800 m (up to 6 m, not
  a beacon to the sky); during a run, a ring (6 m round) with a column at its next point.
- **Givers** (`missions/givers`): at each offered crime start within 150 m a person stands on
  the sidewalk facing the road, in a blazer of the series colour (`People::giver`, after the
  24 variants). They go while a run is on. They are unseen (the start's beacon marks it) till
  their talk begins; taxi fares are seen, waiting.
- **Talks:** standing still for 0.6 s within 3 m of a giver (8 m in a car) cuts to a
  TV-reporter shot: a 32° lens 2.1 m in front, the giver in the left of the picture, the
  player hidden, a lower-third bar in the series colour with the key. The giver babbles and
  a forearm comes up in stiff gestures. E takes the job; moving 12 m off declines.
- **Babble** (`audio/babble`; see [sound](#sound)): synthesized gibberish standing in for
  any description. Syllables (a vowel, 60 % after a noise-burst consonant) in phrases of 3–8
  with pauses; a glottal pulse train with intonation and vibrato through two formant
  resonators. A man's voice is 100–135 Hz and a woman's 195–235 Hz, by mission. The jaw
  reads the same schedule (`openness`), so it moves with the sound.
- **HUD:** a compass in the lower left, turned with the camera, over a minimap
  (`MapView::mini`: the map's picture as a textured disc, the town's fine layer while the disc
  lies in it, the world's otherwise, the highways clipped to it; the player an arrow in the
  middle). It reaches about 200 m on foot, 450 m in a car and 5 km flying, eased between. The
  offered start of each crime series as dots at their place (on the rim when further), or the
  objective as an arrow on the rim with its distance. The
  percentage is under it, a timer at the top (red for the last 10 s) with a checkpoint run's
  count under it, and an arrow at the screen edge points to an objective off screen.
- **Map** (`map_view`, `map_image`): M while playing (or flying the free camera, centred on
  it) opens a full-screen map and pauses the game. Flying, the compass and its 5 km minimap
  show at the camera too (not in shots). Two pictures are drawn once per game on threads (2048 px each): the town's 16 km
  square at 8 m a pixel and the whole world at 80 m (land shaded by height, plots as light
  blocks, streets thin, main roads white; tested). The town's square lies over the world and
  fades out past 16 m a screen pixel, as its roads grow too thin. The highways are lines over
  both at their true width (at least 2.5 px), orange, brighter on a viaduct. The full map
  shares local street data with the compass and shows its harbours and chaser.
  The player is an arrow, offered starts are dots in their series colours, and the next
  point in a run is a ring. Drag pans and the wheel zooms round the cursor, out to the
  whole world (the other towns, the
  highways between them); a scale bar in the corner. Blue triangles mark civilian
  airports throughout the world. Press A to cycle through them or C to centre
  the map on the megacity. Runway lines also show at military bases. `--act map` opens
  the map for a shot.
- **Checkpoint runs:** reach each ring in order (within 6 m, on foot or driving); the last
  passes. A timed run fails at 0:00. Backspace gives a run up. Either way the end shows for
  4 s in the middle ("MISSION PASSED", or "MISSION FAILED" and why); a failed run can be
  taken again from its giver. `--mission N` starts one with the player 12 m short of its
  first ring (for shots).
- **Deliveries:** a ring at the pick-up, then one at the drop-off ("pick up" / "drop off"
  under the timer). A kept-car delivery loads only into a car and counts only in that car at
  the drop-off. A bar at the top right shows its damage, and a wreck fails the run.
- **Fares:** in order, one at a time. While the player drives a taxi the next open fare
  waits at its start as a passer-by under a yellow beacon, with an arrowed compass blip.
  Stopping the taxi within 10 m starts it: they get in at once, and the meter (the timer)
  runs to the drop-off. Out of the taxi for 5 s and they walk off (failed).
- **Chaser deliveries:** once the package is aboard, a black sedan spawns in traffic 70–200 m
  off and hunts the player (a white compass blip). Staying within 7 m of it for 2 s (net) is
  caught, which fails the run. A lost chaser is replaced after 12 s; at the end it drives on
  as traffic.
- **Car damage** (`Cars::hurt`): each crash adds (closing speed − 4 m/s) / 40 to the driven
  car in it, so a full-throttle hit on a parked car does about 0.3. Lying on its side or roof
  for 2 s wrecks it at once. A car that is gone counts as wrecked.
- **Smoke and fire** (`Cars::fires`): a crash at over 30 m/s sets the engine smoking, thicker
  over 8 s, black once it burns; after 8 s it catches fire. The smoke drifts with
  `Play::kWind`.
- **Explosion** (`Cars::explode`, `Play::explosions`): 7 s after catching fire the car blows
  up once: a flash, a fireball flung out and up with black smoke (`Particles::burst`), a
  boom, and the car thrown up 7.5 m/s with a spin about a level axis. The driver is thrown
  out beside it; anyone within 9 m is knocked over (harder nearer). The shell is drawn
  charred (all matt, rusty black, `VehicleDraw::burnt`), smokes on while its fire dies down
  over 25 s, and cannot be got into (tested).

### Progress (`missions/progress`)
- `missions.txt` next to the exe: a line per seed, `<seed>: <passed ids>`, ending in `trophy`
  once the seed is complete. Bad lines and words are skipped; each change saves at once.
- One percentage per seed, over all 75 missions.
- **Trophy:** passing the 75th shows an award screen for 8 s, a gold cup painted from
  `missions/cup` (a turned profile in shaded strips, `trophy_draw.hpp`). The menu shows the
  cup from then on for that seed.

## Traffic and pedestrians

Both live only near the player. None exist in fly mode.

### Traffic (`traffic/*`)
- **Lane graph:** built from the roads, driving on the right. Lanes run inside kerbside
  parking, and links join them at junctions. Dead ends turn round.
- **Cars:** up to 20 in the home town's downtown and offices, 12 in its other
  neighbourhoods, 8 in another town, 5 in a village and 6 out of town (`trafficAt`, per cell
  round the player; tested). Every one is a Jolt vehicle, so crashes are physical.
- **Taxis:** a yellow sedan with a roof sign (`Model::Taxi`), one traffic car in 8 and 12 %
  of downtown kerb parking. Like any car, a taxi stops for a player in its path.
- **Jacking:** E beside any traffic car (not a chaser) going slower than 8 m/s takes it over
  (`Traffic::takeCar`, `Cars::adopt`): the driver is pulled out as a pedestrian and walks to
  the nearest walkway.
  - They spawn 70–200 m away on lanes over loaded colliders, cast down from their lane's
    surface (`Lanes::height`: the viaduct's deck, or the street under it). Traffic and
     pedestrians spawn outside the final camera's frustum, with extra attempts for the
     first two seconds after a player spawn or teleport.
  - **Levels:** obstacles carry a height; drivers and walkers ignore those more than 3 m
    above or below them, so traffic on the viaduct and on the street beneath pass (tested).
  - They are removed past 260 m, or when wrecked out of the way.
- **Drivers:** pure pursuit with a state machine: cruise, follow, yield, crashed, recover,
  rejoin and chase.
  - **Chase** (a mission's chaser): within 35 m it drives straight at the player, slower the
    closer and stopping 4 m short, so it trails a fleeing car and pins a stopped one. Further
    off it takes the lanes, at each choice the one ending nearest the player, at up to
    26 m/s, ignoring lane speeds, other cars and junction holds.
  - They sense along their route, not along a straight ray, so bends work.
  - They see traffic, the player, driven and knocked cars, and pedestrians (cars stop for
    them).
- **Junctions:** held first come, first served, with 6 s of patience so nothing deadlocks.
- **Hit cars** react physically, then carry on where they were going.

### Pedestrians (`crowd/*`)
- **Sidewalk graph:** walkways on the sidewalks, links round corners and marked crossings.
  At a square the walkways along its front split, and two loops lead through it (past the
  civic steps) and back out either way.
- **Walkers:** up to 40, by how busy the place round the player is (`footfall`, the average
  here and 60 m off each way; a walker also appears at a spot with its footfall as chance):
  1 downtown and in the small centres, 0.45 in office neighbourhoods, 0.2 residential, 0.12
  industry, 0.03 in the country, 0.5 more by a square. So about 40 in town, 8 in
  residential streets, one in the country.
  - They stand on the colliders by a ray down.
  - Each has its own Animator and one of the people variants ([people](#people)).
- **What they do:**
  - Walk, wait at crossings (12 s patience), and mostly turn corners rather than cross.
  - Dodge, flee threats, get knocked down, get up and carry on.
- **Bodies:** a kinematic capsule on its own layer ([physics](#physics)). People shove
  each other aside by steering, not by physics.

## Sound

Everything is synthesized (no assets) and pure but the device.

- **Mixer** (`audio/mixer`): voices (`audio::Source`) in the head or at world positions,
  mixed to stereo. Full gain within 4 m, then 4 m / distance, fading to nothing at the voice's
  reach; panned equal-power by where it lies along the listener's right. Gains glide over
  each block (no clicks when a voice moves), and a soft limiter holds the mix (tested).
- **Device** (`speaker`): SDL3, float stereo at 48 kHz, fed from the audio thread under a
  lock; the game steers the mixer under the same lock. It pauses with the menu. Automated
  runs open no device; the mixer is pumped into nothing, so the same code runs.
- **Effects** (`audio/effects`, tested: they sound, stay bounded, end, follow their seed):
  - Gunshot: a noise crack, a low-passed boom, a thud sweeping down, a tail.
  - Engine: firing pulses at two a turn of the revs (harmonics and a half-order rumble that
    grows under load), low-passed brighter and louder with the throttle; revs and load
    glide. No noise in it (it hissed).
  - Tyre squeal: a wobbling 0.8–1 kHz tone in a band of hiss, by slip.
  - Crash thump: a low noise burst and a 55 Hz knock with a metal clank, by strength.
  - Blast: a crack, a deep boom (noise under 220 Hz and a sine sweeping 100 → 32 Hz) and a
    rumbling tail over 3.5 s; louder and lower than the hardest crash (tested).
  - Footstep: a padded heel (a low sine dropping a little, muffled noise, a soft onset) and a
    faint scuff after it, louder running and landing; tested much less bright than the
    knock. Knock: a short hard tick (twice-filtered noise), the fence hit.
- **Game side** (`sounds`): once a frame it puts the listener at the camera and starts and
  stops voices from the game's state; a new game stops them all.
  - A giver's babble plays in the head while they talk.
  - Shots at the player. The driven car's engine follows its revs and throttle
    (`Vehicle::rpm`, `load`), and squeals as it slides sideways (over 2.5 m/s across its
    heading). The two nearest traffic cars within 70 m get engines too, revs from speed
    through made-up gears; a voice stays on its car while it can. The nearest train's nearest
    car within 300 m rumbles, faintly (`audio::Rumble`: low rolling noise brighter with speed,
    a beat once a car length, a faint motor whine; a hum standing).
  - A thump wherever a car's velocity jumps by over 3.5 m/s in a frame (a crash), louder the
    bigger the jump. A footstep at each heel strike (the animator's stride phase crossing 0
    or 0.5, `Animator::footfalls`) and landing, only while the player is on the ground. A
    knock where a fence panel is hit (`Fences::takeKnocks`). A boom where a car blows up
    (`Play::blasts`; heard to 1.2 km).
- **Ambience** (`audio/ambience`): four endless voices in the head, their levels from where
  the camera is (`ambienceLevels`, tested on seed 42), each gliding so places blend. At level
  1 each is a background (RMS 0.04–0.1, peaks under 0.6).
  - Wind: low-passed noise drifting in gusts every 1–4 s; 0.15, more higher up (to 0.8 by
    100 m) and in open country.
  - Surf: a wave every 6–10 s (a 2 s swell, the break, a long wash); full at the shore, gone
    250 m from it.
  - Birds: songs of 3–8 chirps (2–4 kHz sweeps, some trilled) between pauses; 0.6 in the
    countryside, 0.3 in neighbourhoods, a trace downtown, none 80 m up.
  - Hum: distant traffic, brown-noise rumble and slow-beating low tones; downtown, fading
    out 900 m from the centre.
