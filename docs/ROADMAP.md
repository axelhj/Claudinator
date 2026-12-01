# Roadmap

Known issues and the next steps, and nothing else. When a step is done, its entry is deleted
and its article is updated (index: [README.md](README.md)). Lettered parts are steps of their
own, each at least about 11 min of work.

## Known issues
- **Look:**
  - Some water reflections still streak at grazing angles.
  - Asphalt looks navy in sun.
  - Some cliff bands look stepped.
  - Distant glass towers show per-pane noise.
  - Low-detail metro buildings read as bare boxes. Vary their rooflines and add subtle
    façade cues within the far-tile budget (view `metro-skyline`).
  - Dark vertical slabs stand on the far horizon (seed 42, view `city`, top left): cliffs or a
    far-tile fault.
- **Layout:**
  - Office neighbourhoods grow few streets.
  - A few downtown offices stand on lots under 9 m across (seed 42 cell 0, 0; seed 7).
- **Performance:** cell meshes could use early depth tests (as trees do), but their fences
  discard and would need their own draw. The home flyover averages 56 fps, below the
  60 fps target. The metro flyover passes the average and p99 targets, with occasional
  longer stalls. Seed 42's metro takes 8.5 s to reach its first gameplay frame with the
  loading screen covering initial streaming. The target is 5.5 s.
- **Play:** sign posts have no colliders (cars pass through them).

## Next
In this order; feedback after the last step. The context is cleared before each step, so each
says what it needs.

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
    the nearest town plaza; dying fails the run in progress.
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

- **82 Aircraft handling:** increase coast-down drag at 0% throttle for aeroplanes and
  helicopters. The helicopter should descend at minimum input, with the governor and
  near-ground lift behaving consistently. Aeroplanes should brake at 0% after runway
  touchdown and have up to 10% reverse thrust at low speed on the ground, including
  when backing out of bushes. Keep the aircraft upright through moderate-speed taxi
  turns. Make rudder input produce a visible yaw and lateral response on the ground and
  in flight, with measurable sideslip, enough authority for a slight overcorrection
  into the wind, and a sustained heading change of around 45°.
  Check coast-down, helicopter descent, landing rollout, reverse, taxi turns and rudder
  response.

- **83 Larger travel regions:** increase each playable region's width and length tenfold.
  Keep land and water traversable, and check cell keys, terrain streaming and physics
  precision at the expanded distances.
