# Roadmap

Known issues and the next steps, and not much else. When a step is done, its entry is deleted
and its article is updated (index: [README.md](README.md)). The most recently finished step is recorded for step count continuity. A step without
a lettered substep is a stage.
Split larger steps into lettered substeps and keep the remaining IDs as completed entries are
removed. Each step or lettered substep is sized for about 11 minutes or more.

# Possible follow-up improvements

- Listen to the character of the aircraft and motorboat engines from the pilot's
  seat or helm and from an exterior camera. Recorded stereo output covers
  engine levels and distance falloff.

# Next

Last implemented step is 98.

The world overhaul uses the seven photographs in `docs/example/` as art
references. Seed 42 is the composition and performance reference. Every region
uses the same seeded rules, with different landforms, weather and development.
Use low oblique countryside views and street-level views to judge what works on
foot. Use aerial views and fast flyovers to check composition and streaming.

| Reference | What to carry into the world |
| --- | --- |
| [Nature 1](example/nature1.jpg) | A compact highland with unequal ridges, scree and dark woods framing an enclosed blue lake. Keep a green foreground and let distant ridges recede into blue haze. |
| [Nature 2](example/nature2.jpg) | Long, smooth grassy valleys with clear hill silhouettes. Group huge cumulus towers with fine edges and broad patches of sunlight between their shadows. |
| [Nature 3](example/nature3.jpg) | Continuous rolling fields with different crops, gold and green stands, rows readable at foot level, and twin wheel tracks that follow the land. |
| [Nature 4](example/nature4.jpeg) | Occasional dry outcrops and gullies with ochre rock strata, scree, straw grass and irregular scrub. Reserve this sharp relief for local features. |
| [Nature 5](example/nature5.jpeg) | Dense forest with differently aged stands, bright deciduous crowns near dark conifers, and cool fog lying across hollows below clear ridges. |
| [Village](example/village1.jpg) | Buildings gathered around a winding lane in a clearing, surrounded by irregular woods, open fields and small outbuildings. |
| [City](example/city1.jpg) | An inhabited riverfront with a bridge, tree-lined banks and a skyline of varied heights, silhouettes and materials behind it. |

## 99. Watersheds, inland water and crossings

### 99a. Drainage graph and inspection map

- Plan catchments over a coarse regional heightfield. Resolve depressions with
  priority flood, identify potential lake basins with defined spill levels, and
  accumulate flow through the downhill graph. Verify outlet reachability and
  runoff conservation. Inspect the mainland's drainage and potential basins in
  a reproducible map.

### 99b. Streamed rivers and lakes

- Select stable outlets and share boundary samples so adjacent regions agree at
  their joins. Refine channels and banks locally from the coarse drainage graph.
- Build one river from headwaters through a valley to a lowland outlet, an
  enclosed upland lake, and smaller wetland pockets. Use stable segment IDs and
  spatial indexing. Carve continuous beds into the same height query used by
  terrain and collision. Generate the channel surface with a downstream grade,
  width from catchment flow, and controlled bends. Reuse depth and reflectance
  cues from the ocean for water where appropriate. Give still lakes, flowing
  rivers and the coast distinct colour and movement.

### 99c. Crossings, floodplains and gameplay

- Expose water and floodplain reservations before road, rail, airfield and plot
  placement. Select short, near-perpendicular bridge crossings with dry
  approaches. Keep navigable water and existing boat controls consistent.
  Add wet gravel, reeds, riparian trees and seasonal floodplain colours from the
  same bank distance and moisture queries. Check outlets, mesh joins, bridge
  collision and far water silhouettes from a continuous flight.

## 100. Forest, grassland, farmland and rock

- Blend landscape cover from elevation, slope, exposure, moisture, distance to
  water and seeded variation. Share those values across tree species, understory,
  grass, crops, rocks and near/far ground colour. Shape broad openings and long
  uneven forest edges at landscape scale, and mix species and ages within stands.
- Use close vegetation meshes in the foreground, clusters and impostors in the
  middle distance, and canopy colour and height at distance. Keep mature forest
  dense around valleys and villages, with glades and scrub on the margins.
  Preserve consistent placement and tint across LODs. Scale apparent density by
  coverage before adding instances.
- Shape fields into irregular parcels on workable slopes with crisp boundaries
  and access paths, unfenced where crop production needs them. Align the rows and
  wheel tracks to follow their parcel and slope. Reuse the same crop and row
  data for close plants and distant colour. Use short turf, dense meadow,
  flowering clumps, dry stalks, sedges and exposed earth where conditions suit
  them. Add angular outcrops and talus to selected dry gullies and ridge faces.
- Check grass and rows at eye level, a forest edge and glade, the dry outcrop,
  and the continuous hand-off from foreground trees to distant canopy.

## 101. Valley fog, cloud families and time of day

- Layer cool aerial haze with low fog that pools near water and in sheltered
  valleys, dissolves into clear air above the tops, and varies over the day.
  Derive fog depth and extent from the landscape and weather. Keep roads and
  silhouettes readable in normal play and retain a reproducible inspection time.
- Drive the cloud renderer, sky reflections and ground shadows from shared
  weather. Give tall cumulus separated towers, softer distant banks and clear
  windows. Blend towards low overcast for quiet village views and sparse high
  streaks or broken clouds for warm field views. Grow fine edge detail where
  it resolves on screen. Use bounded sampling and the existing depth-aware
  half-resolution compositing. Tune shadow contrast so cloud breaks read across
  large meadows and the water and sky agree about the light.
- Check from below, through and above cloud. Inspect sunrise/sunset fields,
  a clear noon waterfront, and a misty forest from ridge height and inside it.

## 102. Villages, city edges and waterfronts

- Place village centres and roads in clearings and along contour-friendly ground.
  Use the existing frontage and building mix policies to build clusters of roof
  heights, finishes, yards, sheds, civic buildings and a few small businesses.
  Taper building density through gardens, pasture and trees. Keep longer views
  through the village and place taller trees away from entrances and sightlines.
- Give a city riverbanks, a bridge approach, a planted promenade and a continuous
  street frontage with real shop windows. Place lower masonry on selected
  blocks, modern towers in irregular groups and distinct roof silhouettes
  behind the banks. Blend the built area into woods, fields and neighboring
  districts with connected roads and pedestrian routes.
- Verify building entrances, slopes, traffic and walking routes in one village
  and at one city waterfront before expanding the same rules to other regions.

## 103. World coverage and performance

- Review every reference view on seed 42, then traverse another seed, the
  coastline, the mainland and an outer region. Check on foot, in a car, from a
  low aircraft and from altitude. Capture comparable views with stable seed,
  weather and time. Look for cell edges, tile patterns, changes in palette at
  LOD hand-offs, straight terrain bands and disappearing water or clouds.
- Measure planning and streaming time, pending cells, upload and mesh memory,
  and GPU timings for terrain, foliage, water and clouds. Use the existing
  street and flyover benchmarks, plus a low pass from a valley into the forest.
  Keep the live street target of 60 FPS and p99 below 28 ms on the reference
  GPU. Keep availability and p99 on the low flight close to its measured
  baseline. Resolve regressions at the scale that caused them.
- Keep regional sampling bounded and deterministic. Cache expensive watershed
  and land-cover data once per region or tile; use coarse approximations beyond
  the detailed cells. Refine terrain where geometric error is visible and
  budget foliage, water and cloud detail by screen coverage. Verify adjacent
  tiles and LODs, secondary seeds, and the Debug and Release suites.
