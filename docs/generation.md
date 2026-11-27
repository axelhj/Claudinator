# Procedural generation

Everything below comes from the seed and is pure, with no GL, and unit-tested. Run
`--map out.png` for a picture of the plan.

## The plan (one per seed, `town::Plan`)
- **Island:** a noisy disc (radius about 3.5 km) of blended landscapes: beach, plains, hills,
  a ridge and a rocky coast. Downtown sits at the origin behind a gentle beach; the island
  slides to fit the town, not the other way round.
- **Neighbourhoods:**
  - About 600 m apart, with greenbelts between them.
  - Each has a zone (downtown, office, residential or industrial), a street frame turned in
    15° steps, a reach and a density.
- **Streets** are grown, not gridded:
  - A collector runs both ways from the centre, with branches every 60–115 m to one or both
    sides.
  - Branches drift as they go, join a street they come near, or end in a cul-de-sac.
  - Downtown alone gets an irregular grid.
- **Main roads:**
  - A wandering ring road (330–650 m out) runs through built land round downtown.
  - Spokes join it.
  - Arterials link the neighbourhoods along a minimum spanning tree.
- **Plots** line the streets. Downtown plots are 18–34 m; 7 % of them, and the plaza, are
  parks.
- **Farms:**
  - Sites sit on a jittered 600 m grid; each point belongs to the nearest site's farm.
  - Each farm has its own field grid (100–160 × 80–130 m, turned) with a crop per field, and
    its farmyard field is pasture.
  - A farmstead (barn and farmhouse) stands where the site is farmland at least 40 m off the
    main roads.
- **Farm tracks** (`tracks.cpp`): every farmstead gets one.
  - The track leaves the yard to the front and runs along field edges.
  - It crosses at most half a field to the nearest road and ends where it first meets one.
  - Where that route would cross built land or sea, it goes straight from the yard's edge
    instead.

## Cells (`gen::generateCell`, on worker threads)
- **Placements:**
  - buildings on their plots;
  - sheds in back yards;
  - farmsteads;
  - parks: no building, trees on a loose 10 m grid, bush clumps, a hedge with a gap in each
    side.
- **Ground:**
  - terrain;
  - crop fields (draped);
  - farm tracks (two ruts);
  - the canopy shell;
  - roads ([roads.md](roads.md));
  - downtown paving (`CityGround`: 4 m slabs out to 40 m from a street, not on the plaza or
    parks).
- **Fences:**
  - Every residential and industrial plot is fenced, built or empty; 8 % of front yards are
    open.
  - Post-and-rail fences run along arterials through farmland, open where a farm track meets
    the road.
  - None stand round fields.
- **Plants:** gardens, street trees, parks and forest. Forest grows on wild land and upland
  pasture, off roads, plots and tracks. Placement and rendering are in [trees.md](trees.md).

## On purpose
- **Fields are dropped, not cut:** a field a farm track crosses stays grass; cutting it
  would leave odd slivers.
- **Pads:** a building's pad is the highest ground under its footprint, with a skirt down
  ([buildings.md](buildings.md)).

## History
- **6 and 6R:** neighbourhoods, roads, fences and farms. The review fixes brought grown
  streets, frontage plots, smaller villas, sheds and draped crop fields.
- **7E:** downtown at half the scale, open field edges, neighbourhoods 600 m apart.
- **32:** more fences.
- **33:** paving and parks.
- **35:** farm tracks.
