# Roadmap

Known issues and the next steps, and nothing else. When a step is done, its entry is deleted
and its article is updated (index: [README.md](README.md)). Lettered parts are steps of their
own, each at least about 11 min of work.

## Known issues
- **Look:**
  - Ocean swells streak at grazing angles.
  - Asphalt looks navy in sun.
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
In this order; feedback after the last step. The context is cleared before each step, so each
says what it needs.

- **75 Regions and true-scale metropolises** (first: the other steps build on it):
  - **75a Regions:** the world becomes a catalogue of rectangular regions, 100-1000 km a side,
    placed loosely (not on a grid), metropolitan areas thousands of km apart (about 10 000 km).
    Each is its own plan frame (local coordinates from its origin, so floats stay small): its
    terrain (land and coast), its cities, towns and villages, all planned up front, and roads
    built only between the places nearest each other (the far ones need none). The catalogue is
    pure, per seed, cheap; one region is active (today's island is the home region). Region
    cells are for generating layouts and roads only; LOD and streaming keep the cell grid (it
    grows to the region's size; check `grid::key` packing). Cities are on an equal footing,
    different sizes (up to a 12 M metro). Tests (spacing, determinism, sizes).
  - **75b Ticket machines:** a machine on every station platform; E opens a numbered list of
    destinations (this region's stations and the other regions' main stations), a number key
    picks one and the player is there at once (on the platform). Another region rebuilds the
    world with the loading frame (like a new game; the trains themselves don't change).
    Missions stay in the home region for now.
  - **75c Metro layout up front:** a metro's districts at lifelike scale and in real
    proportions for its population (12 M: a few km² of downtown, midtown and commercial
    corridors, dense inner residential, thousands of km² of suburban sprawl, upscale hills and
    waterfront, industrial belts, the docks district (76) on its coast, an airport), and a
    freeway web (radials and rings) with arterials on a mile grid, all planned up front.
  - **75d Neighbourhoods on demand:** a district's streets and plots are generated per layout
    tile (about 2 km) near the player on the workers, deterministic and cached; plan queries
    (plots, roads, sidewalks, parking) go through the tiles; LOD streaming unchanged. Start-up
    no slower than now (5.5 s to the first frame).
  - **75e Scale pass:** the map (M) and compass at metro scale, traffic and crowd density by
    district, far tiles and the skyline over a 60 km city, a flyover for frame times and memory;
    a test that the residential plots house about the metro's population.
- **76 Docks district and the sea** (a district of a coastal region, not tied to one city):
  - **76a The docks:** a container terminal (quays, gantry cranes, container stacks, big
    freighters moored: static meshes, warehouses, a road in) and a marina with a small boatyard
    (boardwalk, pontoons, moored sailboats and motorboats, sailboats ashore on boat stands, boat
    sheds, a chandlery, a harbour master's office); colliders; views.
  - **76b Ships and swell:** freighters, sailboats and motorboats moving on fixed paths (in
    and out of the docks, along the coast), riding the waves; a long-period swell (100-200 m
    waves, 10-14 s) in the ocean, the same on the CPU so boats ride it (and the grazing-angle
    streaks in Known issues looked at).
- **77 Drivable boats:** Jolt buoyancy, a motorboat and a small sailboat (wind from one
  direction, the sail trimmed itself), boarding at a pontoon with E, a wake, a follow camera;
  tests (floats level, top speed, turns, beaches).
- **78 Car parks** (the decks are driven on: colliders throughout):
  - **78a Surface lots** at shops, offices, stations and squares: painted bays, kerbs, lamps,
    trees, entrances from the street, parked cars to take (traffic doesn't use them).
  - **78b Multi-storey garages** in the cities: ramps, decks, columns, barriers, lights inside,
    a roof deck, parked cars on every deck, entrance and exit; driveable throughout.
- **79 Guns and health:**
  - **79a Weapons:** keys 1-5 pick a category and pressing again toggles within it: 1 melee
    (knife), 2 light (handguns), 3 automatic (compact and large machine guns), 4 shotguns,
    5 special (rocket launcher, flamethrower, minigun); the wheel steps through them on foot. A
    panel shows the weapon, its category and ammo for 2 s. The player starts with the knife and a
    handgun and picks up the rest (with ammo) round the towns; the heaviest only at the air
    force base. Every gun reuses the aim and fire animations (heavy ones held lower), each its
    own recoil, rate, spread and sound; rockets are projectiles that explode
    (`Particles::burst`), the flamethrower a particle stream that sets people and cars alight,
    the minigun spins up; the knife needs a short slash clip. Tests.
  - **79b Health:** damage from shots, blasts, fire, falls and cars; a health bar; low health
    tones the screen down (grey, darker edges); dying fades out and the player comes back at
    the nearest town plaza or clinic (a new small civic building with a red cross); dying fails
    the run in progress.
  - **79c Hostile pedestrians:** a few carry handguns, fewer larger guns; provoked (shot at,
    hit, aimed at, a car hit beside them) some may turn hostile: they draw, shoot inaccurately
    and follow the player on foot, taking a car to chase one who drives (the chaser's driving);
    they give up far behind.
- **80 Interiors** (only for the building the player has entered):
  - **80a Entering:** front doors open with E or by walking in (houses, shops, offices,
    towers); inside, the building's own shell to its real size and floors (floor to floor is
    already 3.3-4.4 m: lifelike, no change needed), slabs, ceilings, lights, no sun leaking in;
    colliders; out again by the door. Seen from outside, windows keep their shader interiors.
  - **80b Layouts:** rooms and halls by type (house: living room, kitchen, bedrooms; shop: the
    floor and a back room; office: open plan round a core; tower: a core with stairs and
    elevators), stairs between floors, elevators (a floor by number, like the station lift),
    a little furniture (tables, chairs, a kitchen stove, beds, sofas, desks); a tower's floor
    is generated when the player reaches it. Tests (rooms within the footprint, stairs reach).
- **81 Cars up close:**
  - **81a Interiors:** every car model has one: seats, dashboard, steering wheel, door cards;
    one detailed interior per model drawn near (by distance), a plain dark one further; windows
    let it be seen; fewer traffic and parked cars if the close detail gets heavy.
  - **81b Doors and getting in:** doors as hinged parts; the player walks to the driver's
    door, opens it, gets in, sits and closes it, and the reverse to get out (new clips); a driver
    pulled out of a taken traffic car; hands on the wheel, which turns with the steering.
  - **81c Out of sight:** new pedestrians (and traffic) appear quickly at the start and after a
    teleport, but only far off or behind the camera, never popping up in view.
