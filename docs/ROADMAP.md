# Roadmap

Known issues and the next steps, and nothing else. When a step is done, its entry is deleted
and its article is updated (index: [README.md](README.md)). Lettered parts are steps of their
own, each under about 7 min.

## Known issues
- **Roads:**
  - At some T-junctions a sidewalk runs across the mouth of the joining street.
  - There are gaps at some sidewalk edges and between road pieces.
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
- **37 Porch collision:** static boxes for the deck, steps, posts and rails. Each riser is
  under the player's 0.35 m step-up, so the deck is walkable and the rails block. Test: a
  capsule walks up onto the deck and a rail stops it.
- **38 T-junction sidewalks:** cut a sidewalk where another street's mouth meets it, and
  close the edge gaps.
- **39 Missions:** about 75 missions in 5 colour-coded series of 15. Four series are crime
  runs; the fifth is taxi fares.
  - **Finding them:** mostly by driving about. No titles or descriptions: a compass in the
    lower corner and markers at the screen edge point the way.
  - **Series:** each has a home area where most of its starts lie, though they can vary.
  - **Progress:** one percentage over all of them, and a trophy at 100 %.
  - 39a **Model** (pure):
    - A mission has a start, a series and a run of checkpoints, or a pick-up and a drop-off.
    - It may have a timer and a condition (a given car kept unwrecked, a chaser on you).
    - A state machine runs waiting → active → passed / failed. Tested.
  - 39b **Generation** (pure):
    - 5 × 15 missions per seed, deterministic, each series round its home area.
    - Checkpoint runs have 3–6 checkpoints on roads. Deliveries cross half the island or all
      of it (1.5–5 km).
    - Every point is reachable by road. Tested.
  - 39c **Progress file:** `missions.txt` next to the exe holds each seed's passed mission
    ids. The completion percentage covers all series. Tested on a temporary path.
  - 39d **Compass and markers:**
    - A compass in the lower corner shows the active objective, or else the nearest open
      starts in their series colours.
    - An arrow at the screen edge points to an objective off screen.
    - Coloured checkpoint rings and start beacons stand in the world.
  - 39e **Mission giver:**
    - At each start a person in the series colour stands on the sidewalk.
    - Stopping by them cuts to a TV-reporter framing: half-body, to one side, talking to the
      camera with a flapping jaw (a jaw bone in the rig) and stiff gestures.
    - E accepts; driving off declines.
  - 39f **Babble voice:** the project's first sound. Gibberish is synthesized (a pitch per
    giver) and played through SDL3 audio. It stands in for any description.
  - 39g **Checkpoint runs:** rings in order, the timer, pass and fail.
  - 39h **Deliveries:** pick up a package and drop it across the island. Crime variants: in a
    stolen car that must not be wrecked, against the clock, or with a chaser on your tail
    (a chase mode for drivers).
  - 39i **Taxis:**
    - Yellow taxis (a sedan with a roof sign) appear in traffic and parked.
    - Standing in a taxi's path stops it. E takes over: the driver gets out and walks off.
  - 39j **Fares (the fifth series):** in a taxi, the next of its 15 fares waits at a
    sidewalk beacon. Pull up and they get in; drive them there before the meter runs out.
  - 39k **Trophy:** at 100 % an award screen shows a procedural gold cup. It stays in the
    menu after that, and in the progress file.
- **40 Bigger window:** play and flyover open at 1920×1080 (2.25× today's area), shrunk to
  fit the display if it is smaller. Shots stay 1280×720, so checkpoints compare. Re-measure
  the flyover baseline.
- **41 Lusher forest:** the forests are the 22 m greenbelt rings round each neighbourhood,
  and they read as monotonous circles.
  - 41a **Shape:** groves spill out of the belt into the countryside with noise, and
    clearings break them up. They are dense in the middle and ragged at the edges, so no
    ring shape shows.
  - 41b **Lush:** stands of one species in patches, young and old trees, an understorey of
    bushes and saplings, and shrubby edges.
  - 41c **Check:** a forest flyover against the plant budget (the forest from above is
    already the expensive view).
- **42 Neighbourhood squares:**
  - 42a **Civic building** (a new type): a court or town hall, symmetric, in brick or
    stone, with a columned portico, a pediment, steps, a cupola and a flagpole. Showcase and
    tests.
  - 42b **Squares:** each residential and office neighbourhood reserves a square on its
    collector near the centre. It is paved, with trees in rows and benches, and the civic
    building stands on one side. Pedestrians walk across it.
- **43 City variety:**
  - 43a **Low downtown patches:** some downtown blocks, chosen by noise away from the plaza,
    are low-rise (at most 5 floors): old offices, brick lofts, small warehouses.
  - 43b **Suburban villa** (a new type): American, not Victorian. 1–2 floors, low and wide,
    with a low-pitch roof, often an attached garage, plain windows, and plain low-saturation
    pastels.
  - 43c **Suburbs round downtown:** the land between the ring and the first neighbourhoods
    becomes suburban streets of these villas, not greenbelt and woods.
  - 43d **Mixed neighbourhoods:** one or two flex buildings per neighbourhood (a low office
    front with a workshop hall behind) at the square or on the outskirts.
  - 43e **Downtown links:** downtown streets carry on across the ring into the nearest
    neighbourhoods' streets, and every neighbourhood within about 1.5 km gets its own
    arterial to the ring, not only the spanning-tree link.
- **44 Highway viaduct:** in or near the city, a stretch of highway that
  rises over a street on several spans.
  - 44a **Route:** a highway road kind, 2 × 2 lanes with shoulders and a median barrier
    (about 24 m), on the main road into downtown. Where it crosses a street it passes over:
    no junction, so the street runs on beneath. It shows on the map.
  - 44b **Deck profile:** ramps up on gentle grades to about 6 m of clearance over the street
    and back down. Road meshes and lanes use the deck height there instead of the ground.
  - 44c **Structure:** girder spans on piers about 30 m apart, with abutments, barriers and
    light poles, at three LODs. The street, its sidewalks and its traffic stay clear between
    the piers.
  - 44d **Play:** the deck, barriers and piers are colliders. Traffic drives over and under,
    and a `viaduct` view.
- **45 Sound effects and pavement holes** (the last step):
  - 45a **Mixer:** 39f's SDL3 audio grows into a small mixer of synthesized voices (no
    assets), each with a world position: quieter with distance, panned by the camera.
    Pure and tested.
  - 45b **Effects:** gunshots, a car engine whose pitch follows the revs (the player's car
    and the nearest traffic), tyre squeal, crash thumps, footsteps, knocked fence panels.
  - 45c **Ambience:** wind, surf near the coast, birds in the countryside, a hum of traffic
    downtown.
  - 45d **Pavement holes:** rectangular holes show through where some pavements meet
    (sidewalks, downtown paving, the plaza). Find them on seed 42, close them, and test that
    the ground there is covered.
