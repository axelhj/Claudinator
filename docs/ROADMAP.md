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
- **39 Missions:** a crime atmosphere and taxi jobs.
  - **Scale:** a fixed number per seed: 30 jobs and 10 taxi fares (40 in all). Each passes
    once.
  - **Progress:** a completion percentage, and a trophy at 100 %. Getting there should be
    hard or take long.
  - 39a **Model** (pure):
    - Objectives: go to, get into a car, deliver a car, beat a timer, stop a car, take down
      a person, pick up a passenger.
    - A state machine runs offered → active → passed / failed. It fails on the timer, a
      target escaping past 300 m, the mission car wrecked, or the player down.
    - Tested.
  - 39b **Places:** each job's start (a sidewalk spot) and targets come from the plan:
    warehouse yards, farmsteads, cul-de-sacs, downtown blocks, house doors. Deterministic per
    seed, reachable by road, tested.
  - 39c **Progress file:** `missions.txt` next to the game's exe holds the passed mission ids
    for each seed. It is read at start and written on each pass. Tested on a temporary path.
  - 39d **HUD and markers:**
    - Objective text, a timer, pass and fail banners, and the percentage.
    - A beacon at the objective, and an arrow at the screen edge when it is off screen.
  - 39e **Mission giver:**
    - The person stands on the sidewalk near each open job's start.
    - Walking up to them cuts to a close shot framed like a TV news reporter: half-body,
      to one side, facing the camera, with the street behind.
    - They talk at you in a cartoonish, mechanical way: a flapping jaw (a jaw bone in the
      rig) and a stiff gesture loop, with subtitles.
    - E accepts; walking off declines.
  - 39f **Babble voice:** the project's first sound. Gibberish syllables are synthesized
    (a pitch per giver, no assets) and played through SDL3 audio while the giver talks.
  - 39g **Jobs, driving:** steal a given parked car and deliver it unwrecked (crash kicks
    count as damage); a getaway through checkpoints to a garage against the clock.
  - 39h **Jobs, rough:**
    - Chase a fleeing car and stop it, by shooting its tyres or ramming it. Drivers get a
      flee mode.
    - Take down a target who runs when shot at.
    - Courier: pick up a package on foot, then drive it.
  - 39i **Taxis:**
    - Yellow taxis (a sedan with a roof sign) appear in traffic and parked.
    - Standing in a taxi's path makes it stop. E takes over: the driver gets out and walks
      off.
    - A parked taxi can be taken too.
  - 39j **Fares:**
    - In a taxi, a fare waits at a sidewalk beacon. Stop beside them and they get in.
    - Drive them to their destination before the meter runs out.
    - The 10 fares are fixed per seed and offered in turn.
  - 39k **Trophy:** at 100 % an award screen shows a procedural gold cup. It stays in the
    menu after that, and in the progress file.
- **40 Bigger window:** play and flyover open at 1536×864 (120 % of 1280×720). Shots stay
  1280×720, so checkpoints compare. Re-measure the flyover baseline.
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
- **44 Highway bridge** (the last step):
  - 44a **Route:** a new highway road kind, 2 × 2 lanes with shoulders and a median barrier
    (about 24 m). The plan picks a crossing per seed over the widest bay, or a valley, and
    joins it to arterials at both ends. It shows on the map.
  - 44b **Deck profile:** ramps up to about 20 m of clearance with gentle grades. Road
    meshes and lanes use the deck height instead of the ground, and nothing grows under the
    ramps.
  - 44c **Structure:**
    - Several girder spans on piers about 50 m apart, with a longer main span over the
      channel.
    - Abutments, barriers and light poles.
    - Three LODs.
  - 44d **Play:** the deck, barriers and piers are colliders. Traffic drives over it, and a
    `bridge` view.
