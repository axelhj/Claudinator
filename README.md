# town: a procedural coastal island town

Nine continents form a wrapping world 62,914.56 km across. Each seed picks an ordinary mainland city for your first missions.
A background survey groups 25 provinces into each 1,310.72 km region. Travel plans the destination province and up to three neighbours in detail. Terrain and buildings stream in 256 m cells.

| File | What it is |
|---|---|
| [AGENTS.md](AGENTS.md) | Project agent instructions |
| [Source index](CLAUDE.md#where-things-are) | Where to find each subsystem |
| [Test guide](tests/README.md) | Test presets and targeted checks |
| [Regression checklist](tests/requirements.md) | Player requirements, named tests and visual checks |

## Map and travel

Press **M** to open the map and **G** to see all nine continents. Press **G** again to return to the last view. At world scale a selection of airports helps you find the settled areas. Zoom in for individual airfields.
Scroll over a distant coast to zoom in. Right-click on the world map to travel to that location, even beside a yellow triangle. Zoom in to select an airport gate. Game time pauses while the destination loads. **Esc** cancels the journey.
On the home island, **B** cycles through five fronts. Right-click red crossed swords to travel to the battle.
The map plots each military unit within 150 km of you or the free camera.
Orange and blue show the two sides. Dots mark personnel, squares mark ground
equipment and triangles mark aircraft and drones. Zoom in to separate overlapping
markers. Panning leaves the 150 km radius centered on you.
**J** cycles jet airports in the current planning window. Yellow marks large airports and
red marks widebody airports with 4,400 m runways, a perpendicular 3,200 m strip,
linked taxiways, grass infields and a second apron. Right-click either triangle to
arrive at the gate. Yellow bays at red airport gates hold a go-kart and golf cart.
Look behind civilian hangars for a Formula racer in a chequered bay. Press **F** to drive it.
It reaches 100 km/h in about 2.7 s and tops out at 360 km/h.
Walk into the terminal at either large airport and press **F** at the blue ticket machine.
Choose **1** for home, **8** for the desert or **9** for the jungle. Airports 2–7 serve the other regions.
The first page always returns to those same airports. Use **Left/Right** for additional local terminals. Desert and jungle regions have roughly one tenth as many civilian airfields per km² of land.
Local ticket machines open on your stop, marked in gold. Blue marks the rest of your line. Regional trains share local tracks through turnouts and can cover over 4,000 km.
**Tab** switches between local and high-speed stops. Press **F** beside a stopped train to ride.
On a regional map, press **P** to visit the nearest mountain passes in turn, or **Shift+P** to start with the highest. The violet route shows the road. Zoom out to see approximate main roads in orange and dashed rail lines across a continent. Leave the map still to load scenic routes. Right-click a violet double peak to travel to the pass.

**A** cycles all civilian airports, including blue airstrips. **R** cycles local stations. **Q** finds quarries. Right-click a quarry to arrive at its gate. On the desert map **O** cycles oases.
**Shift+A** cycles Miljet bases. **H** cycles harbours, **S** cycles showrooms,
**C** cycles cities and **Shift+C** cycles overseas cities. Zoom in
to see country roads, then local streets and farm tracks. Gravel roads appear in ochre.
Drag to pan, scroll to zoom and left-click to place a pin. Right-click to travel
and close the map. In debug flight the camera keeps its height above the surface.
Cars and boats travel with you and stop. Aircraft arrive in level flight.
On foot you can arrive swimming. A car seeks dry land or a bridge. Leaving a train by map puts you on foot.
If you die with no towns in the surrounding provinces you recover at the regional airport.

In flight, under a parachute and in the free camera, the minimap follows horizontal speed.
Hover or climb vertically for a 200 m radius with street detail. The expanded map has its own zoom.

Airport, harbour and showroom markers appear when the map opens.
Mint triangles mark showrooms. Hover over one for the showroom type. Terrain
tiles, local roads and smaller village markers fill in as you pan and zoom.
For sites tied to coordinates in the earlier layout, use `--reference-world`. On seed 42, `--view farm-entrance` shows the shared drive and tyre tracks by the farm at X −472, Z 8579. Grass and shrubs leave the paths clear.

On seed 42, use `--view airport-gate --play --act map` for the first jet airport or `--view runway-approach --play --act map` for the second. Use `map-travel` to test landing at the gate.

Press **F** to interact, board or exit a vehicle, use a lift or accept a job. Stop by a coloured beacon in any vehicle you control to accept. Leaving it ends the job. A taxi picks up fares automatically.
Press **F2** to respawn the last vehicle you controlled this session at your current position. You start seated with a fresh vehicle, facing your current direction. The choice carries across journeys. Trains are passenger transport.
**Shift+F** takes over a nearby boat from the helm. **E** draws or holsters
your weapon. In the developer and replay cameras, **E** still moves the camera up.

## Shops and health

Look for **Odd** behind the fuel pumps or **Sandwiches** on the runway side of the airport tower. Walk inside and press **F** at the counter. Each $5 sandwich restores up to half your health. Cash is unlimited.

Look for green circles on either map to find basement shops in dense neighbourhoods. Find the iron railing in the back alley, walk down the steps and press **F** at the counter. Use the arrows to preview weapons, **F** or **Enter** to buy or refill, **1–9** to buy directly, or **Esc** to close.

Showrooms have an open entrance between two breakable glass displays. You can ride through a display or shoot it out. Inside an office lobby, press **F** beside your motorcycle to get back on.
Apartment blocks have furnished homes, shared halls, stairs and lifts. Shops on the ground floor usually open onto the street. Look for residents in the rooms and carports below the buildings.

Approach a window at street level to see the nearest furnished ground floor.
The range eases from 32 m on foot to 18 m at speed. Windows shot out from
indoors stay broken after you leave. You can see into the exposed rooms of
the nearest damaged building within 150 m. Tiny black dots mark fuel pumps
on both maps. At regional scale you see service stops, designated plots and
stations already found by the local map scan.

## Saved worlds

Select the same seed to resume its clock, conflicts and destruction. A background worker advances distant fires once a minute during play.
Wildfires last up to five real hours including time away. During startup, **Advancing time** catches up fires while the player and daylight clocks stay put. Burned stumps and wrecks glow as they cool, then retain pale ash for two to four game days. Exploded cars darken gradually over eight minutes.
The game saves after 30 seconds, then once a minute, on region changes and on normal exit. Each seed has its own SQLite file under
`worlds/seed-<number>-regional.sqlite3` in the SDL preferences folder for Claudinator/town. The earlier layout keeps its separate `seed-<number>.sqlite3` file.
Regions share the simulation step and time of day. A changed layout fingerprint clears that region's history on the next save. Player position and passing traffic start fresh.
The same database stores completed missions, trophies and import status in one `missions_progress` row per seed. Earlier two-table saves are merged automatically. Each seed imports its entries once from `missions.txt` in the SDL application base directory, leaving that file intact.

## Police and damage

Open **Help** from the pause menu for controls and a guide to wanted levels. A yellow **+** means a witness report is pending. A red **+** means police have an active report. Both can appear together. The upper-right digits show severity and the search radius around the latest reported incident. An asterisk means a unit is tracking you. Pause to see the damage since your last spawn and your lifetime total.
Witnesses can report damage, injuries and disturbances after three minutes. Damage to police property triggers an immediate report. Patrols also investigate smoke.
Blue flashing map blips identify units that spotted you. Get more than a kilometre away to break contact. Higher levels can bring helicopters and a SCRAM van. Reports fade over 20 minutes of play. Respawning after defeat ends the search.

## Fences

Walking into a fence stops you. Hedges resist briefly as people and vehicles push through. Vehicles, soldiers and gunfire can knock down light panels and their frames. Wooden fences and hedges can catch fire, spread it to adjacent sections and burn away.
Wide avenues can have a central tree-lined promenade with benches and hedges. Some have one or two rows of parallel, diagonal or perpendicular parking, with trees between groups of bays. Sidewalks and paved forecourts have road grip. The planting strips stay soft.
Shots leave splinters in wood, sparks on metal, pale chips on masonry and black scraps on tyres. Breaking windows scatter reflective shards. Vehicles push grass and low plants aside as they pass.

## Seasons and traffic

In the pause menu, **Traffic density** changes moving road traffic from 2% to 600% of local demand. Reset restores 100%. The choice lasts for the session, including journeys to other regions. Extra drivers enter as lanes clear. Reducing the setting lets nearby vehicles pass out of view first.

Press **O** to cycle summer, autumn, winter and spring. **P** cycles automatic
weather, rain, snow, sunshine, sun with scattered clouds and dry overcast. The 15-minute cycle includes 30 seconds of dusk, 90 seconds of night and 30 seconds of dawn. **I** skips to night or morning. In an overturned
car, **I** first rights the car and leaves the clock alone.

Automatic winter weather and forced snow put invisible ice on paved roads about every 2 km. Driving near a glacier in summer does not add ice.
Winter keeps snow cover between showers. Waterways remain navigable.
For repeatable views use `--tree-season winter` and choose
`--weather auto`, `clear`, `rain`, `snow`, `sunshine`, `scattered` or `overcast`. Clear stops precipitation
while keeping the seasonal light and ground cover. Sunshine also clears the
clouds. Winter ground snow and the day/night cycle stay in place.

Use `--view lake-cottage` for the porch and `--view lake-cottage-high` for the shoreline on seed 42. Press **F** near slow traffic to take a car or bike. Hold **Shift** to run to the door.
After spinning tail first, a fresh **A** or **D** steers the nose left or right. Holding through the spin keeps the wheel input. Deliberate reverse is unchanged.
Look for the Saetta V8 in coastal traffic and upscale driveways.
Both trims turn more tightly near 90 km/h. At speed, stability assist catches excess yaw on paved roads. Pull the handbrake to let the
rear slide, then release and straighten the wheel to regain grip. To spin
a donut, use full throttle and hard steering from rest or about 20 km/h.
On a bike, open the throttle on a straight paved road for a clutch-assisted
launch. Steer into a developing skid to help the rear tyre regain grip.
Listen for a brief ignition cut and a drop in pitch on each upshift.
The cruiser has the longest pause between gears.

On foot, press **1** to cycle between flares, a knife and bare hands. Fire a flare into the sky to signal. A hot flare can start a fire outside winter and snow. Press **2** for pistols,
**3** for automatic weapons and shotguns, or **4** for the rocket launcher,
flamethrower and minigun. Press the same key again to cycle through
equipment you own. **5–8** select cameras. Gunfire, flames and rockets
can destroy aircraft parked in hangars. Caches supply 600 rounds for each
ordinary firearm and 3,000 for each military weapon. Carrying military
ammunition adds a field pack.

At a military airfield, fly the fighter or the attack helicopter. Hold the
**left mouse button** or **Z** for the cannon and the **right mouse button**
or **X** for powered missiles. Press **C** in the attack helicopter for an
incendiary missile, or in the fighter to drop a heavy unguided bomb.
Bombs inherit your velocity and fall under gravity. The fireball expands
to a 20 m radius. Within 10 m of the impact, small buildings start to
collapse and steel frames lose cladding on the struck floor. Buildings
farther out can catch fire up to 20 m away. Trees are uprooted within
10 m, stripped of their crowns out
to 15 m and ignited out to 25 m. Use `--view fire-bomb` and
`--view fire-bomb-after` for the same strike at two times. Both aircraft have
unlimited ammunition and share a cooldown between missile and payload
releases. Allow 0.34 s after a missile and 0.65 s after a bomb. The hatch clunks shut when you release a bomb. The cockpit sight follows the nose. Allow for the cannon rounds
dropping and slowing over distance.

A tiny orange dot marks an isolated abandoned airstrip. Walk into the painted timber hangar and press **F** near the twin-prop bomber to board. It has no cannon or missiles. Hold **C** to drop five bombs per second.

In first person, move the mouse up to 180° either way to look behind
you in a car or aircraft. The view recentres after a pause.
In the chase view of any plane or helicopter, move the mouse to look
around. The view holds that angle relative to the aircraft for 15 seconds
after the last mouse movement, then eases back behind it.

Press **R** during play to review up to the last 15 seconds. Gameplay pauses. The camera changes its distance and speed as you walk, swim, ride, drive or fly.
In the fighter and attack helicopter, the camera rises over roofs and ridges. It picks a starting offset for the most recent strike and slows to quarter speed near bomb and missile impacts.

- **Arrow keys** or **WASD** move horizontally. Release them to keep following from the new offset.
- **E** raises the camera and **Q** lowers it. The selected height setting persists.
- Move the mouse to take over aiming. Use the wheel to zoom.
- **Space** pauses or resumes. **[** and **]** seek one second at a time.
- **R** or **Esc** returns to live play. Playback also ends automatically.

For a repeatable strike and resume check use
`--view pilot --play --act fly-replay --shot replay.png` or replace
`pilot` with `attack-heli`.

### Swimming and parachutes

Walk or jump into deep water to swim. Use **WASD** and hold **Shift** for
a faster crawl. Release the controls to tread water. You can board a slow
boat with **F** and walk out of the shallows.

In the air, press **F** to eject from a fighter or jump from the small
civilian jet. Press **F** again to deploy your parachute. You tumble for
about 1.5 seconds and turn into the airflow. Pulling during the tumble
queues deployment. Without a pull, you stay in freefall. The wing takes
about a second to inflate, or half a second at high airspeed.

After the tumble, **Left/Right** steer gently in freefall. Hold **Up**
to tuck into a faster dive or **Down** to spread out and slow the fall.
After inflation, tap **Up** for forward trim. Hold it for a steep dive
that can reach 250 km/h downwind. **Down** flares the wing. Allow room to
recover. In the dive test the pilot lost about 290 m reaching top speed
and another 84 m slowing to 8.5 m/s down. The HUD shows height and airspeed
relative to the wind. The top corner still shows speed relative to the world.
Pressing **F** once it starts opening cuts it away for the rest of that jump.
A gentle water landing leads straight into swimming. A hard impact can kill you.

For repeatable views use `--view pilot --play --act parachute` or replace
`parachute` with `freefall`, `tuck` or `chute-dive`. Use `--view beach --play --act swim` to see the crawl.

### Aircraft controls

Look for small, single-seat prop planes on open stretches of beach. Press
**F** to board one. They face along a clear run of sand for takeoff.

Fixed-wing aircraft coast on the runway at idle. Hold **S** to reduce
power, brake the wheels and eventually reverse. **Space** adds air drag. In steady flight, release the controls and press **H** for autopilot. It holds heading, altitude above sea level and airspeed.
Propeller planes have no warning beeps. In jets and helicopters, pilot alerts
play through the headset and briefly lower other sounds during each pulse. A single repeating beep signals excessive descent.
A two-tone call warns of a wing stall or loss of rotor lift.
A rapid high beep takes priority when the projected flight path meets terrain or water.

In either helicopter use **W/S** for collective, **Up/Down** for pitch and **Left/Right** for roll.
**A/D** turns the nose slowly up to 4 km/h and reaches maximum rate at 20 km/h of horizontal speed.
Tilting the rotor trades lift for acceleration. Counter the bank and add collective to hold your height.
With the rotor up to speed, release the controls in level flight and press
**H** to hold heading, horizontal velocity and altitude above sea level.
Watch for rising terrain. Press **H** again or move a flight control to resume manual flight.
Hold **S** through touchdown to put weight on the skids and stop sliding.

Watch the wingtips near trees. A fast strike against a trunk, even high
in the crown, can bring down a plane. In a helicopter, brushing foliage
slows the rotor and reduces lift. Clear the branches to recover speed.
Hitting a trunk with a spinning blade can stop the rotor entirely.
At a news studio, press **F** by the lobby lift to reach the roof. Approach the helicopter and press **F** again to board it. Use `--view newsroof --play --act fly-hover` to see the minimap in a hover.

[Battle](https://github.com/axelhj/battle/tree/c2e976bb0d687dbf7531219f709d65eb14bfda3c)
runs both forces, including their aircraft and drones. Five independent battles
open at different times across the home island. When one ends, its troops and
works clear out and a new battle starts in another district. Damage to the
town remains. The minimap shows the same units as the large map within
the current minimap radius. Orange and blue stripes on
sleeves, chest panels and vehicles identify each side. Heavy impacts breach
individual bays of framed buildings. Glass falls out, and blackened beams,
rubble and blocked stairs remain on the stricken floor. Industrial sites show
torn metal cladding. Each storey can burn independently. Dropped bombs also
leave shallow craters in soil clear of foundations and transport surfaces.

Walk down either ramp of a completed trench. At a ladder, press **F** to
climb down or back up. Guards take turns in the underground rooms, with
five or seven seats around a field desk. Wait for a soldier to clear the
ladder before following. Battle determines which sites have a shelter,
parapet, sandbags or armour. Excavations clear intersecting houses and avoid steel frames.

Look for passengers in transports. Troops and vehicles can push past you.
Soldiers may fire harmless warning shots into the ground near civilians.
Damage a unit and that side's
riflemen and tanks can return fire until you respawn. These reactions use
no Battle ammunition. Flames can catch on soldiers and fighters, including
aircraft on the apron. Kills remove people from Battle and leave bodies
where they fell. Moving troops and military vehicles knock down breakable
fence panels. Hitting an exposed soldier with a car at a closing speed of
at least 18 km/h counts as a casualty and makes that side hostile.

Listen for the delay between seeing an explosion and hearing its rumble.
Sound takes about three seconds per kilometre. Heavy blasts can carry up to
30 km and smaller ones up to 16 km. Smoke from vehicles, people, trees,
buildings and ground fires rises with the wind. From a distance, nearby
fires merge into a larger column.

Use `--view battle-front` to watch the opening or `--view battle-after`
to inspect the street after the first bombing. Use `--view battle-horizon`
for a valley panorama or add `--play --act map` for the whole region.
The `battle-troops` and `battle-motor` views line up the uniforms and equipment
on the runway. Use `battle-transport`, `battle-cover` and `battle-losses`
to inspect passengers, defences and casualties on seed 42. The views
`battle-ladder` and `battle-dugout` show the hatch and room at the same site.

The widening flamethrower jet can light bark or the outer leaves.
Fire can jump between trees. In summer, watch for embers creeping along
the ground after the trunks have burnt. Sweep the flamethrower along a wall
or aim upstairs to ignite more rooms. Outside fires take about 15 seconds to spread
inside. Panes turn grey, then red, then flicker yellow. After another minute,
heat can blow out about half a floor’s wall sections together. Direct blasts
open individual bays immediately. A severe house fire can cave in the roof
after two hours. Only explosions bring down the walls and upper floors.
Larger houses can withstand several hits. About half the garden sheds store gas bottles
that can explode after 40–90 seconds of fire.

For repeatable captures use seed 42 with `--view fire-before`, `fire-room`,
`fire-rooms`, `fire-vent`, `fire-collapse`, `fire-shell` or `fire-rubble`. Compare `fire-room`
and `fire-rooms` to see a second hit upstairs. See `fire-glass` at impact and `fire-bank` after the fire.
Use `fire-steel` for industrial damage and `fire-crater` for a hillside strike.

Missiles and heavy cannon hits tear away individual sections of tower walls.
Repeated explosive hits on a floor can ignite the two adjacent storeys.
Ordinary tower fires stay on one floor. Sustained heat can strip roughly
half the glass and concrete around a burning floor, leaving the steel frame.
Four missile or bomb hits on one upper storey drop the slab inside its steel rim.
Fallen sections raise dust as they land, then leave solid rubble banks.
Compare `fire-street`, `fire-dust`, `fire-wall` and `fire-deck`.
Compare `--view fire-highrise` with `fire-highrise-after` on seed 42 for two
strikes on floor 25 of a 35-storey tower. Compare `fire-napalm` with
`fire-inside` for the 15-second delay before a house fire moves inside.

Use `fire-char` for a house that burnt out, `fire-office` for a local floor fire, and `fire-grove` or
`fire-snag` for a woodland fire. Use `--view attack-heli --play --act watch`
for the helicopter on its pad, or `--view bunks --play --act enter` to see
inside a remote barracks.

Press **F** beside a bike to mount it or pull the rider off and take over.
The riding jacket stays on after dismounting. Flying a fighter or attack helicopter gives you a flight suit.
The cruiser reaches 180 km/h in four gears. The café bike has five gears and reaches 230 km/h.
The two red sport finishes reach 280 km/h and the supersport reaches 320 km/h.
Both have six gears. All shift automatically.

The bars, fork and front mudguard follow the front wheel. The suspension settles over small bumps.
Use the **arrow keys** to lean in any direction. In first person the camera follows your head and stays level unless you look around.
At a crest, **Up** tips the nose down and **Down** tips it up. Once airborne, leaning only changes your pose.
At walking speed the bars turn a long way with little lean. Banking builds
from about 17 km/h and reaches its full range by 30 km/h. Tap **A** or **D**
for up to 150 ms to make a small correction. After 0.4 seconds, switch sides for rapid countersteering.
Hold **W** to reserve grip for drive. At full lean the bike calls for 20% of the power left after drag, subject to tyre grip.
Roll off to tighten a committed turn.
Apply **W** or **S** to open the line again as the tyres accelerate or brake.

Full throttle on pavement brings the supersport and red café bikes to
about 4,000 RPM as the clutch engages. On any bike, hold **S** through
a stop, then release and press it again to reverse. Below about 22 km/h,
**Space** uses both brakes unless already sliding. At higher speeds it
locks the rear wheel.

Hard braking or acceleration while leaned over can break rear grip.
If the rear steps out, ease off the brake and steer into the slide.
The bars have extra range until the tyres line up again. Loose ground
still gives much less grip. At road speed, a sustained skid of
about 45 degrees tips the bike over. The rider separates as the bike
rolls. The fallen bike slides for up to about 30 metres on the ground.
Once it settles, press **F** nearby to lift it and ride again.

For a wheelie, start upright at up to **250 km/h** on the
supersport or **100 km/h** on the other bikes, including the red café.
The starting limit scales with peak power per kilogram. You can keep a
wheelie going past that speed. If you try above the limit, release **Down**
and press again after slowing down. For a short lift, hold **W** and tap
**Down** (or **Up + Down** together). Hold **W + Down** and the
bike can tip over backwards in about two seconds. Release **W** or **Down**
briefly to lower the front. Press it again before touchdown to lift the nose. During a wheelie the rider looks over the bars and **Down** controls lift only.
The rider keeps some power on until the front touches down.

Keep either control released to land. Braking brings the front down faster
and can make it bounce. Release **Down** before starting another lift.
For a stoppie above 30 km/h, hold **Up** with **S** or **Space** and
release **Up** to ease the rear back down.

On seed 42, use `--view archipelago` for the chain of inhabited islands,
`--view island-quay` for the waterfront or `--view island-marina` for the
boat berths. Follow the offshore groups with `--view island-chain`,
`--view island-homestead` and `--view island-pier`. Walk down a jetty and
press **F** beside the boat to take it out. See `--view island-cliffs`,
`island-concrete` and `island-boathouse` for cliff coasts and sheltered
landings. Use `--view pine-floor` for moss
or `--view leaf-floor --tree-season autumn` for woodland litter. The
`heath` and `scrub` views show shrub groups at two distances.

On foot, trees gain extra branches and foliage within 20 m and individual
leaf and needle geometry within 7 m. Flying up to 100 m above ground keeps
3D trees in a 50–100 m radius depending on frame time. Try `--view canopy-50m`
and `--view woods` to compare heights. For pavement across terrain detail
levels, use `--view runway-approach` or `--view distant-airport`.

Use `--view county-drive` to see winding cross-country roads. Paved farm lanes are 4 m wide.
About half of very remote single-property approaches stay dirt. Use `--showcase dirt --view dirt-clay` or `dirt-ruts` to inspect the worn wheel paths.
On seed 42, `--view crosstown` shows a four-ramp diamond linking a cross-city road with an interregional highway.

For the new airport layouts use `--view hub-crossing` or `--view hub-apron`.
Try `hill-pass`, `upland-pass` or `high-traverse` for hillside routes and `coastal-range` for headlands.
Use `lake-island` for an island home and `mountain-lake` for a highland basin.
Use `far-peaks` for distant ranges. Beyond the home island, highlands and lowlands vary over 50 to 5,000 km.

Use `--region 7 --view oasis`, `dunes`, `cactus`, `desert-village` or `desert-fort` for the desert.
Other viewpoints include `local-station`, `local-crossing`, `local-interchange`, `terminal-hall`, `air-tickets`, `beach-village`, `stone-quarter`, `city-pond`, `interchange`, `underpass`, `railbridge`, `foundation` and `roof-entry`.

Run `python3 scripts/season_gallery.py --game ./build/release/town` to capture
the seasons, streets and rider lineup. Open `docs/season-gallery.html` and
press **C** to compare matching views, then drag the divider.

## Tech stack
- Vulkan, SDL3, GLM, ImGui, doctest, Jolt, MSYS2 Clang and Ninja
- Install the SQLite 3 development package alongside the other build libraries.
- Install the LuaJIT 2.1 or Lua 5.1+ development libraries before configuring.
  CMake embeds the Battle modules from the vendored snapshot in the executable.
  To check all vendored sources against the current commit, run
  `git status --short -- third_party`. An empty listing means Git sees no changes.
  If Ninja warns of a premature end of file or stale dependency information,
  run `cmake --build --preset release -- -t recompact` with other builds stopped.
  Check the next build with `cmake --build --preset release -- -n -d explain`.
- **No assets:** uses hash noise; buildings, plants, cars, people and sounds are all generated in code.

## Constraints

- **There are no visible grids**
  - Streets curve, branch and end in cul-de-sacs.
  - Only town centres have a grid feel (downtown and the small centres), loose and
    irregular, Nothing lines up with the cells. This is to give a "life-like" dynamic to the world.
- **Houses, other structures and nature:**
  - Are somewhat modest but with decent variation due to the parameterized floor plans and footprints. The engine loads chunks or cells of the world but the buildings are not aligned to those.
  - Some addresses have sheds and garages in the yards.
- **Neighbourhoods:**
  - These are small villages or cities with fenced plots, and a square with a civic building. I intended for more varied and sometimes more central placement of this but it remains to be adjusted.
- **Gameplay and missions:**
  - The game is third person with missions centered on A-to-B activities.
  - One percentage, and a trophy at 100 %.

Built with Claude Code & Codex.

The interactive build uses Vulkan. See [the Vulkan renderer guide](VULKAN_PORT.md) for render modes and performance checks.
