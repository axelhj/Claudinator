# Environment

The world the seed makes: its look, the plan, roads, buildings and where plants grow. All of
it is pure (no GL), deterministic and unit-tested; `--map out.png` draws the plan (the town's
16 km square; `out-world.png` beside it: the whole world).

## Direction

- **Feel:** a sunny US-coast town in the Charleston / Savannah / Galveston mould.
- **Downtown:** glass towers and brick blocks behind a gentle beach, on paved slab ground with
  parks.
- **Residential:** pastel clapboard Victorians with contrasting trim, bay windows, porches and
  shingle roofs. Houses, sheds and barns have painted boards up their corners and, near, along
  their roofs' eaves and gable edges (`MeshBuilder::roofTrim`); siding and trim are matte.
- **Inland:** warehouses and industry, then farms with barns, crop fields, pasture and dirt
  tracks.
- **Wild land:** mixed broadleaf, live oak and pine forest on hills and a ridge. Palms near
  the shore.
- **Light:** bright sun, cumulus clouds of varied size and darkness, ACES tonemapping.
- **Taste:** what the user asked for is in [what the user wants](README.md#what-the-user-wants).

## Generation

### The regional plan (`town::Plan`)
- **World:** the starting town and the megacity share a mainland and the same map.
  The original mainland continues inland into a larger continent. The old strait
  and a few offshore islands remain. The 1,638 km world streams on a 256 m cell grid.
  The `continent` and `outer-coast` testing views show the larger landmass.
- **Population:** settlements have seeded population targets, up to 12 million for a
  megacity. Its downtown centres share one district network on the mainland.
  The main centre moves to buildable ground if the preferred site lands in mountains
  or a bay.
  Megacity districts are capped at 45% of inland mainland tiles, leaving room below half
  for smaller settlements and infrastructure. High-rise housing and offices dominate
  the built-up area. Suburbs and open space sit along the fringe. Inland valleys can carry curved bypasses
  and connecting arterials, while steep land and airfields stay clear. The region also
  reserves coastal and inland land for docks and airports. Highway grades are limited to
  7.5% and arterial grades to 10%.
  The residential capacity test samples generated plots and uses usable floor area to
  allow for about 12 million residents in the largest region for seed 42. The M map opens
  at megacity scale in flight and can be zoomed and panned.
- **Megacity neighbourhoods:** workers build streets and plots in 2.048 km layout tiles, each
  with independently seeded neighbourhoods. Rendering, colliders, parking and actor graphs
  read the same cached data. Buildable shared edges have matching street crossings on both
  sides. The `megacity-wide` and `megacity-street` views show the area from the air and sidewalk.
  Outside the home region, a settlement links to its nearest earlier settlement on the
  same island within 10 km if a road can reach it.
- **Island:** a noisy disc (radius about 3.5 km) of blended landscapes: beach, plains, hills,
  a ridge and a rocky coast. Downtown sits at the origin behind a gentle beach; the island
  slides to fit the town, not the other way round. The plain rolls into rounded knolls (up to
  `kPlainHills` 38 m, under a gentle swell) faded in from 2.5 km off the town, so the home
  town keeps its flat ground (tested: within 12 m round it, up to 50 m far out).
  Low dry coastal ground is raised to 0.8 m above mean sea level. The lift blends
  in over the lowest 0.3 m of beach, where waves still wash ashore.
- **Mainland:** behind the island, ten times as wide (radius 30 km, 60–75 km across), fused to
  it: the larger of the two shores and (smoothly) heights, so the town's island keeps its own
  ground. Its coast runs 1.2 km inside the island's back coast and stays calm within 5 km of
  the town; past 11 km come broad bays and headlands, capes and coves. Its landscapes come
  from sites on a 6 km grid, typed by broad noise so mountains make ranges (their ridges
  running much the same way, 7–16 km long, up to about 1.2 km high), none within 12 km of the
  town. Where its coast lies inside the island it rises over 3 km, no cliff. The town's
  neighbourhoods stay on the island (its own shore). The plan still builds in about a second
  (tested); view `inland`.
- **Second island:** a noisy disc (radius 9 km, bays, headlands, coves) off the mainland's
  side towards the town (40–70° round from it, about 30 km away), across a strait 2.2 km wide
  where its axis crosses (`straitMain`, `straitFar`), inside the world. Its landscapes come
  from the mainland's site grid, grown to cover it; fused like the mainland.
- **Other towns** (`towns.cpp`): first two cities on the mainland (15 km or more out) and two
  on the second island, 6 km apart; then up to five towns 4.5–13 km out, 3.5 km apart; then
  villages anywhere on the land, about 45 on the mainland and 10 on the second island, 3 km
  from any other (seed 42: 45 and 9). All on dry, gentle, low land clear of the neighbourhoods
  and roads already placed. A city is a downtown (a short-block grid 290 m round its centre:
  offices, lofts and a quarter high-rises, 14 cars a cell) with three or four neighbourhoods
  700 m round it (an office park, an industrial one, the rest homes), taking in hills (a rise
  of 16 m over 90 m allowed); in 60 % of seeds the mainland's first city grows into a
  pair with a twin city 1350 m off, where the gap between them is free (its first
  neighbourhood faces the first city's downtown, so the two meet; tested; view
  `twin-cities`); a town is a residential
  neighbourhood with a small centre and one or two more round it (one may be industrial); a village is one
  smaller neighbourhood of narrow streets (6.5 m, 1.5 m sidewalks, no kerbside parking, no
  square). Each is linked to the nearest town or village already linked on its land by a road
  routed over the land (`route.cpp`: A* on a 120 m grid; no sea or cliffs near the nodes,
  climbs and mountains cost more, neighbourhoods cost 7× a metre so links go round them; then
  straightened where the ground allows, corners too tight for a 90 m radius dropped, and the
  rest rounded where the arc stays clear; then long runs meander, `route.hpp: Wind`, bends
  to alternate sides outside the neighbourhoods where the ground stays clear: a highway 28 m
  every 380 m, a country road 42 m every 260 m; tested): a city or town by highway, a
  village by an 8 m country road (view `lane`). A link leaving a town alongside one already built (within 40 m) branches off
  it after their last shared point, at 40° or more; otherwise its ends join the nearest street
  point where it leaves each town. Links go round other towns' neighbourhoods but straight out
  of their own. The second island's first city is linked last, from one of the five mainland
  settlements nearest the strait, over the strait's bridge. Missions stay in the home town. `--map` also writes a 32 km
  `-region` map; views `town`, `city`, `village`.
- **Wild land** (`wild.cpp`): farms only within a belt round each town's roads (the home
  town's 2.5 km, the others' 1.5 km; the edge wandering with noise), and less on high, hilly
  or mountain ground. Beyond
  it the land is wild: forest on the hills and mountainsides, open heath in patches, more of
  it higher up (a dull purple-brown heather tint on the grass only, not its bare earth, at every distance), open grass between
  (tested).
- **Neighbourhoods:**
  - About 600 m apart, with greenbelts between them.
  - Each has a zone (downtown, office, residential or industrial), a street frame turned in
    15° steps, a reach and a density.
  - **Suburbs:** placed last, every 4° round the ring's arc, 190 m past downtown's reach
    (380 m apart, 250 m reach) on dry, gentle land left over by the others. They take only
    what was countryside, so no other region (nor the ring) changes. Their plots are villas
    (a Victorian now and then); no square. They hang off the ring (a street end running on to
    it, else a short arterial) and stay out of the spanning tree and the mission homes.
    Seed 42 has 4 (about 120 plots); view `villas`.
  - **Small centres** (`pickCentres`): the 3 residential or office neighbourhoods with the
    most buildable land round their centres get a small city centre 135 m round it, on a
    smaller scale than downtown. Their grid has 50–80 m blocks and 11 m streets with 3 m
    sidewalks (street trees in pits). The collector grows on out from both ends of the grid
    row nearest the middle, and branches grow off it as elsewhere. Plots there (out to 35 m
    past the grid) are downtown's (18–34 m), built low (lofts, offices) on paving; `zoneAt`
    and `cityAt` count them as downtown (parking, taxis, the ambience). Tested on seeds 42
    and 9; view `centre`.
- **Streets** are grown, not gridded:
  - A collector runs both ways from the centre, with branches every 60–115 m to one or both
    sides.
  - Branches drift as they go, join a street they come near, or end in a cul-de-sac.
  - Outside the home town, a street that would climb more than 7 % turns toward the contour,
    just that steep, so streets wind up hills (tested: none steeper than 12 %). Dead ends are
    settled twice, without a limit on the points dropped (a street may run along a road a
    long way).
  - A collector end that stops short of another road (within 20 m, heading at it) runs on to
    it (`joinLooseEnds`).
  - Downtown and the small centres get irregular grids (`cityGrid`).
- **Main roads:**
  - A wandering ring road (330–650 m out) runs through built land round downtown.
  - Spokes join it.
  - Arterials link the neighbourhoods (not the suburbs) along a minimum spanning tree.
  - Downtown links (`road_links.cpp`): downtown street ends at or past the ring, heading
    out, carry on to the nearest street point of another neighbourhood ahead (450 m, 35°, two
    per neighbourhood). Every neighbourhood within 1.5 km that no street or arterial joins to
    the ring gets its own arterial to it.
  - Where a main road crosses another road, both get the crossing point (snapped to a vertex
    within 3 m): a junction. No two roads cross without one (tested), except under the
    viaduct. View `links`.
  - **Highway** (`highway.cpp`): one arterial becomes a 24 m highway (a median barrier, two
    3.5 m lanes and shoulders each way; orange on the map). It is the one, preferably into
    town and nearest it, with a run of crossings (streets or other arterials) one viaduct can
    fly over: the ramps' feet (snapped to 8 m) clear of its ends, the ring, its junctions and
    its other crossings, at most 1 km. Those crossings get no junction; the roads run on
    beneath. No street end joins it (a short stub that used to is dropped), but at its ends.
    8 of 9 seeds have one (not seed 5).
- **Plots** line the streets. Downtown plots are 18–34 m; 7 % of them, and the plaza, are
  parks, and so are the plots round a point or two (55–90 m: a block or two) in each
  downtown (one in the home town's, 260–420 m out; two in a city's).
- **Dense neighbourhoods** (`Neighbourhood::dense`: half a city's residential ones, a quarter
  elsewhere, not suburbs, villages or small centres): 6.5 m streets with 2 m sidewalks
  (no kerbside parking), shorter blocks, 11–15 m × 22–27 m plots, three in four touching,
  houses only. On their streets the plots are `tight`: the house's lot reaches 3.4 m past the
  front, so its porch stands at the pavement, with no front fence. View `dense`.
- **Farms:**
  - Sites sit on a jittered 600 m grid; each point belongs to the nearest site's farm.
  - Each farm has its own field grid (100–160 × 80–130 m, turned) with a crop per field, and
    its farmyard field is pasture.
  - Up close (LOD 0, drawn within 45 m like grass) the crops stand on their rows
    (`addCropPlants`, tested; views `field`, `wheat`): greens a leafy head every 0.55 m on each
    row, wheat clumps of stalks 0.8 m tall over two rows, hay the same lower; none on a road
    crossing a field or its verge.
  - A farmstead (barn and farmhouse) stands where the site is farmland at least 40 m off the
    main roads and within 1.2 km of some road (`kFarmReach`; further out, fields only).
- **Farm tracks** (`tracks.cpp`): every farmstead gets one; a site whose track finds no way
  (through a neighbourhood, over water) gets no farmstead (`Plan::farmstead`).
  - The track leaves the yard to the front and runs along field edges. Two irregular ruts
    share their cross-section at each bend. Grass grows between the ruts and along the verge.
    The `farm-track` view puts the camera beside a rut.
  - It crosses at most half a field to the nearest road and ends where it first meets one.
  - Where that route would cross built land or sea, it goes straight from the yard's edge
    instead.
- **Airfields** (`airfields.cpp`, `gen/airfield.cpp`; views `airstrip`, `airbase`):
  - Regions aim for three air force bases with 2,400 × 45 m concrete runways, plus
    about eight additional civilian strips with 1,200 × 30 m asphalt runways.
    City outskirts and routes through the countryside provide candidate sites.
    Military bases are spaced at least 8 km apart and the extra civilian strips
    at least 4.4 km from other fields. Terrain and clearance determine the
    final count. Beyond the original mainland, buildable 42 km sectors can host a
    civilian airport and local access road. Dry routes link nearby airfields.
  - The site is the flattest found (sampled every 100 m over the pad, 12 headings), on land,
    clear of the neighbourhoods, the cities and the routes between towns. Its pad is levelled
    into the terrain (`terrain::Pad`, through `Island::ground`), blending back over 80 m. No
    fields, farmsteads or trees on it.
  - Along one side lies a 240 × 130 m concrete apron, facing the nearest road between towns;
    a country road runs from that road (a new vertex, so a junction) to the apron's gate, so it
    never crosses the runway.
  - Markings (not at LOD 2): edge lines, centre line dashes, threshold bars, aiming points, a
    yellow taxi line to the hangar. A big barn-style hangar (red with white trim at the
    airstrip, olive at the base) stands open to the runway. A control tower stands
    beside the gate. Two two-storey barracks sit along the back of each military apron
    (view `base-barracks`). Hangar, tower and barracks have colliders. On the map,
    the runway is dark and the apron is pale.
- **Surface parking:** suitable street parcels near businesses, squares and station approaches
  have drawn bays, kerbs, lamp posts and trees. The entry apron crosses the sidewalk to
  meet the carriageway. Parked cars use the same slots for rendering and physics, while
  through traffic stays on the street. Views `parking` and `station-parking`.
- **Parking garages:** larger city parcels support four levels with parked cars, marked
  bays, columns, barriers, and ceiling fixtures below the open roof deck. Drivers use
  the street apron and alternate between side ramps as they climb. Views `garage` and
  `garage-deck`. Tests drive a car up each ramp using the gameplay wheel physics.
- **Harbours** (`harbour.cpp`, views `docks` and `marina`): flat coastal sites with
  access roads and dredged berths. The container quay has warehouses, crane rails,
  gantry cranes and freighters. The boatyard's boardwalk and ramps reach the pontoons
  and moored boats. The yard has a shed, chandlery, harbour office and sailboats on stands.
  Meshes and colliders use the same local coastal frame and cell ownership. Freighters,
  sailboats and motorboats travel timed routes from the approaches out along the coast
  (view `ships`). Sampled hull depth keeps the routes away from shoals. Hulls use curved
  cross-sections and smooth side normals, sampled less densely at distance.
- **Railway** (`railway.cpp`, `terrain_cut.cpp`, `gen/railway.cpp`; views `railway`,
  `railbridge`): a double-track high-speed loop round the mainland (about 200 km, tested).
  - Waypoints on 40 rays from the mainland's centre, 1.5 km in from the coast (further where
    the coast is hilly), on gentle ground clear of neighbourhoods and airfields. A station
    site beside each mainland town and city and the home town (just outside its
    neighbourhoods, toward the coast, if within 5 km of the loop; 10 km for the home town)
    takes the place of the waypoints near its bearing. Villages the line passes within
    1.5 km of get a station too (4 km apart at least).
  - Routed over the land between them (at most 6 % between nodes, else the road route, else
    straight), round neighbourhoods and airfields, off the main roads' line; resampled every
    20 m and blurred (radius 120 m at the tightest, tested).
  - Graded at 3.5 % at most (tested): the eased ground followed by a rate limit both ways
    round, averaged (cut and fill); 7.5 m over every road it crosses (a bridge, tested), 7 m
    over the sea; level through each station's 220 m platforms (tested).
  - The ground is carved into cuttings (`terrain::Cut` through `Island::ground`: the
    formation's width at its level, sides at 1 in 1.5); deeper than 22 m it is a tunnel, with
    a concrete portal and a dark bore at each mouth. More than 12 m up, over water or over a
    road it is a bridge: a box-girder deck with parapets on piers every 40 m (none over a
    road); elsewhere a grass bank down to the ground.
  - The track: the formation, ballast under each track, rails, concrete sleepers (LOD 0),
    contact wires and masts every 60 m (to LOD 1). Colliders: the formation, deck, ballast
    and banks. No fields, farm tracks, plots, trees or grass by it. On the maps: the line
    (dashed), grey in tunnels; stations as platforms.
  - Stations (`gen/railway`; view `station`): 220 m platforms outside both tracks, 0.76 m
    over the sleepers, paved with a yellow line by the edge and faced in concrete down to the
    ground; canopies on posts over their middle 60 m; a brick building with a glass front
    beyond the platform on the town's side; a footbridge (two stair towers, a glazed span) at
    one end. Colliders for the platforms. The cutting widens around stations to keep
    the surrounding ground clear of the platforms and their ticket machines.

### Cells (`gen::generateCell`, on worker threads)
- **Placements:**
  - buildings on their plots;
  - sheds in back yards;
  - farmsteads;
  - parks: no building, trees on a loose 10 m grid, bush clumps, a hedge with a gap in each
    side, a bench beside most gaps facing in;
  - benches (`Model::Bench`, instanced like the plants; the squares' bench, `square.hpp`):
    also on city sidewalks 3 m wide or more, between street trees every third pitch (33 m) at
    60 %, by the kerb with their backs to the road (walkers keep to the walk's middle). A box
    collider each (tested); view `bench`;
  - squares (`square.hpp`, chosen with the streets: `SquareSite`): a street on every side.
    In a small centre it is the grid's middle block (64–80 m). Elsewhere in a residential or
    office neighbourhood (not a suburb) it is a 38–48 by 34–42 m block beside the collector,
    as near the centre as fits within 120 m where the collector runs straight past: a street
    loop out of the collector closes it, and the square and lot are kept clear of the
    neighbourhood's other streets. The civic building's lot (36 by 30 m) lies across the back
    street, facing the square. The square is paved at sidewalk height (Ground with paved uv,
    run on under the sidewalk), with a stone edge, a row of one tree species down each side
    and benches facing in. Street trees keep off it. Seed 42: 24 squares (3 in small
    centres), 20 civic buildings; view `square`.
- **Ground:**
  - terrain;
  - crop fields (draped);
  - farm tracks (two ruts);
  - roads ([roads](#roads));
  - downtown paving (`CityGround`: 4 m slabs out to 40 m from a street, downtown and in
    small centres, not on the plaza or parks).
- **Fences:**
  - Every residential and industrial plot is fenced, built or empty; 8 % of front yards are
    open.
  - Post-and-rail fences run along arterials through farmland, open where a farm track meets
    the road.
  - None stand round fields.
- **Plants:** gardens, street trees, parks and forest. Forest grows on wild land and upland
  pasture, off roads, plots and tracks.
  - **Ancient trees:** a cell in about seven (`kAncientShare`) tries for one, at 2.4–3× scale
    (a live oak or a broadleaf, about 25–30 m), alone on open, gentle country (pasture, heath,
    meadow): not in a neighbourhood, a wood, a crop field, on a slope, by a road, rail or
    airfield. The same at every LOD; view `ancient`.
  - **Groves** gather round each neighbourhood: blobs of a noise field, much likelier near its
    border, so they leave gaps and spill up to 160 m out (70 m in) instead of drawing a ring.
    Full in the middle, ragged at the edge. In farmland only on pasture, never on crops or a
    farmyard (tested on a seed 42 suburb).
  - **Stands:** 70 m Voronoi patches, each led by one species (80 % of its trees) and of one
    age, from young (0.5–0.7 scale) to old (1.2–1.5). Up close (LOD 0) saplings of the stand
    (more in young ones) and bushes grow under the trees, and shrubs fill the thin band at
    a grove's edge. Views `forest` (from above) and `woods` (inside). A tree keeps 80 % of
    its crown (`crownRadius`, its impostor frame's, times its scale; 3 m at least) off every
    road's corridor, so crowns don't reach over a highway's deck on a slope or a bridge. Live
    oaks spread no wider than about twice their height (6.5–8 m limbs, 10–13 m tall). How they are drawn is in
  [Rendering](rendering.md#trees-and-plants).

### On purpose
- **Fields are dropped, not cut:** a field a farm track crosses stays grass; cutting it
  would leave odd slivers.
- **Pads:** a building's pad is the highest ground under its footprint, with a skirt down
  ([buildings](#buildings)).

## Roads

Road meshes are built per cell from the plan's road polylines (`gen/road_mesh`,
`road_corner`, `road_parts.hpp`).

- **Traffic signs** (`gen/signs`, tested; view `sign`): white faces with a black border on
  shiny aluminium posts, by the kerb (on the verge without a sidewalk), about every 140 m
  along every road but the highway, alternating sides, and before a third of road ends,
  each facing the traffic coming. Two in three carry a short text (SPEED LIMIT 25, ONE WAY,
  YIELD...), the rest a symbol (arrows, chevrons, a slashed ring); `sign.glsl` draws them
  from the seed in the face's window id.

### How they are built
- **Polylines of straight segments.** Bends are mitred, carriageway and sidewalks alike, so
  neighbouring strips meet on the bisector with no gap (tested). No sidewalk crosses another
  road's carriageway (tested at every T-junction mouth on seed 42).
- **Height:** streets and the ring drape: the highest ground within 4 m plus 0.12 m, taken at
  every vertex, so they follow the land. Main roads are graded (`grade.cpp`): level across at
  the highest ground under the whole corridor and 0.5 m beyond (sampled every 2 m across, so
  along a side slope the uphill verge stays under the edge), smoothed along (never under it), at most 12 % (the low side
  raised into a ramp), and pinned to the draped height at their ends and junctions, blending
  at 8 % at most. Banks widen with the height down to the ground (fill only, no cuts); at
  bends too tight for a mitre a flat disc at the grade closes the inside (draped discs only at
  its ends and junctions, not where a bend happens to lie on the ground). Traffic drives the
  grade (`surfaceHeight`). View `graded`.
- **Stacked by rank:** ring 6 cm, arterial 4.5, collector 3, street 1.5. The higher road
  covers a junction. Junctions are shared vertices.
- **Carriageways** (`asphalt.glsl`): each road its own tone, from fresh black to old grey,
  drifting along it; resurfaced 40 m stretches (whole or one side) with sealed seams, utility
  patches, cracks on older stretches (some sealed in black), wheel tracks and an oil line down
  each 3.5 m lane, manhole covers. uv x is metres across (a highway's from its median's edge),
  y metres along the road; junction pieces are marked (tested) and get no lane wear. Roads of
  a kind sharing a vertex lie at different layers, 1.5 mm apart, so their overlaps at
  junctions don't z-fight.
- **Sidewalks:**
  - Cut back from other carriageways and closed by rounded corner pieces at junctions.
  - A road ending at a junction ends flat there when cutting, and cuts only on its own side:
    the sidewalk across a T-junction's mouth runs on whole, also where the road meets at a
    shallow angle or ends in a short stub (tested on lone junctions; views `mouth`,
    `junctions`). An acute corner's cut may lie some way into the next segment, so it still
    gets its pointed sidewalk.
  - Corners also between two roads meeting end to end; the outside of such a bend gets a
    ring sector round the vertex. Where the other road has no sidewalk (the ring road), the
    sidewalk runs on square to its carriageway edge.
  - A corner's arm whose short first segment is cut away whole carries on into the next
    (not through another junction, bending under 20°).
  - Kerb faces where they meet the carriageway.
  - Paved in concrete slabs (`paving.glsl`): a granite kerb top, then 1.5 m slabs in rows,
    each with its own tone and tilt, dark joints with grass in some, the odd newer or stained
    slab, gum spots. Every piece's uv x is metres from its kerb (tested), so corners fan their
    joints round the curve.
  - No holes: every point of a street's corridor near a downtown junction or a cul-de-sac
    mouth (within 1 km) has asphalt or sidewalk over it (tested on seed 42).
  - Painted lines stop at junctions.
- **Cul-de-sacs:**
  - A bulb of radius width/2 + 3.5 m with a sidewalk ring. The ring starts where it meets the
    straight sidewalks, which are joined to it; its inner edge keeps inside the bulb's 16-gon,
    and the whole ring belongs to the end's cell.
  - Bulbs and joint discs are fans in rings about 3 m apart, each vertex at road height, so
    they lie on slopes.
  - After the network is grown, a dead end whose bulb would reach another road either runs on
    and joins it or ends a point sooner (`settleDeadEnds`). Nothing is allowed to cross a
    road or turn back on itself.
- **Banks:** the outer edges slope down to the ground in a 1.6 m bank of terrain material
  (grass, or paving downtown), ending just under the ground. Under them is a skirt. The
  round end of a road that meets nothing (a collector stopping in a field) and a cul-de-sac
  bulb drawn without its sidewalk ring (far off) have a bank all round too (tested).
  Roads lie at small lifts by kind (ring over arterial over collector over street), so
  where a carriageway's edge crosses another road's mouth it has no bank and an asphalt
  skirt: a faint lip, not a pale line across the lower road (tested).

- **Viaduct** (`Viaduct` in `roads.hpp`, mesh in `gen/viaduct`): ramps of 145 m from each
  foot, a constant grade between parabolic vertical curves (6.4 % for the usual 7.4 m), up to
  a plateau over the roads beneath, 6 m clear under the 1.4 m deck. The deck is flat across
  and runs straight between the feet' road heights on the plateau; on the ramps it blends from
  the ground-following road. The road mesh takes its heights from it (`deckHeight`), with no
  banks or skirts there. Up to 4 m over the ground the ramp is fill between retaining walls;
  between the abutments (`a0`, `a1`) the deck is open. Lanes and sidewalks know their road
  (`Lanes::height`), so cars spawn on the deck or the street under it as their lane says.
- **Structure** (`gen/viaduct`, per cell like the roads):
  - Along the whole highway, a Jersey median barrier, open 15 m round its junctions and ends,
    with a double-armed light pole every 48 m.
  - Over the stretch, a parapet on each edge; on the open part an edge beam, a soffit and four
    girders, and piers (a cap beam on three round columns) about 30 m apart. Each pier moves
    along till its columns stand clear of the corridors of the roads beneath (tested), so
    streets, their sidewalks and traffic pass between piers.
  - LOD 2 has no girders, median, poles or stays, a deep fascia and square columns (about a
    quarter of the vertices). Views `viaduct` and `viaduct-under`.
- **The strait's bridge** (`bridgeStrait` in `highway.cpp`): the island's link runs straight
  along the strait's axis from 900 m inland on the mainland to 900 m inland on the island
  (straight at it from 300 m further in), and that stretch is split off as its own highway on
  a `Viaduct` with `bridge` set: 700 m ramps, a deck 40 m over the sea under its girders, piers
  60 m apart, none in the 560 m main span between two pylons in mid strait. Each pylon has a
  leg either side of the deck, 110 m over it, a beam under the deck and one near the top, and
  12 stays a leg each way down to the deck edges (tested: over the sea, ramps under 10 %, an
  open main span, joined to the roads). View `bridge`.
  - It all goes into the cell colliders (LOD 0) with the road mesh: cars drive up the ramps
    and over, players walk the deck, barriers and piers block.

### On purpose
- **Banks instead of walls:** standing on the highest ground means a road sits up to half a
  metre above a slope. A vertical edge showed that as a wall.
- **Lane graph from the roads:** traffic drives on lanes built from these polylines
  ([traffic and pedestrians](gameplay.md#traffic-and-pedestrians)).

## Buildings

### Types
- **Office:** 2–5 storeys of curtain wall, ribbon windows or punched precast, with a lobby,
  a parapet and plant on the roof.
- **High-rise:** an optional podium, a tower of 1–3 setback tiers and a crown (spire,
  pyramid, stepped, mast or flat with plant).
- **Loft:** an old brick loft or office (the office generator's Loft style), 3–5 storeys of
  big arched or casement windows over shopfronts, a cornice and belt course, 60 % with a
  wooden water tank on legs on the roof.
- **Shops** (`gen/shopfront`): 85 % of lofts and half the offices with a glazed ground floor
  get shop fronts on the street wall: shops of two or three bays (a short front is one shop),
  each a painted fascia with a sign board (sign kind 4: its colour, one of 16 names in cream
  capitals with a gilt rim, `sign.glsl`) and a striped canvas awning over each bay reaching
  1.3 m over the sidewalk (stripes up close). No colliders for the awnings.
- **Villa:** an American suburban house (`villa.cpp`), not Victorian. 1–2 storeys, low
  (under 11 m) and at most about 20 m wide with its garage. Pale low-saturation siding
  (sometimes a brick ground floor), a low hipped or side-gabled roof, plain windows, a door
  with a concrete step. Two in three have an attached garage beside the house, set back a
  little, with its own low roof and a panelled door; some have a chimney.
- **Flex:** a low office front (two storeys, ribbon or punched windows, a glass door, a
  canopy, plant on the parapet roof) with a taller corrugated workshop hall behind it, roll-up
  doors in one side wall, a low gabled roof (`flex.cpp`). Plots marked at plan time: in each
  residential (not suburb) and office neighbourhood the roomy plot nearest its square, and
  half the time the one furthest out (seed 42: 32 built in 22 neighbourhoods).
- **Small centres:** offices (40 %) and lofts (60 %), never high-rises or houses (tested).
- **Low downtown patches** (`lowDowntown`): noise picks blocks at least 160 m from the town
  centre (likelier further out), about a quarter of downtown's plots. They take lofts, low
  offices and small warehouses, never high-rises. View `lofts`.
- **Victorian:**
  - 1–3 storeys, sash windows with trim, bay windows and a turret on some.
  - A front, side or hip gable roof with dormers or an attic window, and a chimney.
  - Usually a porch. Close up, paired timber braces join the porch posts to the header.
  - Painted soffits finish the underside of house eaves where they have fascia and rake boards.
- **Barn:** at farmsteads. Gable end to the street, sliding doors, a gambrel or gable roof.
- **Warehouse:** in industry. Corrugated steel with roll-up dock doors and an office annex.
- **Shed:** a garden shed or garage at the back of a yard; half the garages are carports
  (four posts, a flat roof, a fascia in the house colour; colliders for the posts and roof
  only, so one can walk or drive under).
- **Civic:** a court or town hall (`civic.cpp`), symmetric, brick or stone on a plinth. A
  4- or 6-column portico with a pediment (often a clock) over the steps, a cornice, a low
  hipped roof with a cupola, and a flagpole beside the steps. An odd number of bays puts the
  door in the middle. Built facing +z and turned to its front; colliders for the plinth,
  steps, columns and pole.
- **News station** (`town/news`, `gen/news`; view `news`): one in the home town, on the
  roomiest flat office or downtown plot near 350 m from the plaza (none on the plot
  otherwise). Two brick floors with glass bands, a glass front door under a red awning, a red
  band and a white parapet; on the flat roof a helipad (a dark disc, a white ring and H) with
  the news helicopter ([gameplay](gameplay.md)), a stair hut and a 14 m aerial. Its front door
  and the hut are a lift (E). Colliders: the block, the parapet, the hut and the aerial.

### How they are built
- **Params, then mesh:** `randomBuilding(type, seed, lot, front)` makes params, then
  `generateBuilding(m, params, lod)` builds the mesh. Each type has its own file.
- **Facades** (`facade`) repeat window modules per bay. The ground floor can have its own type
  (shops, a door), and so can the top floor (attic).
  - LOD 0: full window modules with reveals, frames and trim.
  - LOD 1: glass panes on a plain wall.
  - LOD 2: a painted facade.
- **Windows** are interior-mapped: a room shows behind the glass.
- **Pads:** the pad is the highest ground under the footprint (everything standing on the
  ground, a Victorian's turret too: tested). Each wall on the pad carries on down to the
  ground as concrete foundation, so the base follows the building's outline; a box round it
  all showed grass inside where the building didn't fill it.
- **Porches** (Victorian):
  - On the door bay, clear of bay windows and the turret.
  - A deck flush with the door's 3 cm threshold, and steps centred on the door.
  - Posts at the corners and either side of the steps, never in front of them; long spans
    split evenly.
  - Front and side rails with balusters (LOD 0), a beam, and a shingled lean-to roof under
    the main eaves.
- **Colliders:** one box round the main body, and boxes for the porch's deck, steps, posts
  and rails (`porchBoxes`, from the same layout as its mesh). Each riser is under the
  player's step-up, so the deck is walkable and the rails block.

### On purpose
- **Door threshold of 3 cm:** a door opening right at the floor put its recess floor in the
  foundation's top face, and the two flickered.
