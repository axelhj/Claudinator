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

Last implemented step is 127.

## Driving, flight and landscape playtest

| Step | Scope and acceptance check |
| --- | --- |
| 128. Highway steering and brakes | At 100 km/h measure a short steering tap, a sustained half-second input and a braking stop. Keep progressive understeer and verify all car classes on asphalt. |
| 129. Aircraft wheel damage and roll | Make exposed landing tyres respond to bullet hits and show deflation. Check taxiing, retracted gear and rotation closer to the wing root. |
| 130. Starter equipment | Display every collectible weapon on accessible tables at the default spawn. Check the equipped knife silhouette and swing in both foot cameras. |
| 131. House partitions and carports | Join the partitions to the outer walls and give open garages a recognisable roof and supports. Inspect bedroom windows and the carport at street distance. |
| 132. Military airport marker | Mark the nearest military gate with a blue triangle on the compass and identify the military airfields on the full map. |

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

## Playtest overhaul

Use the low flight and ground perspectives in [issue 1](issues/issue1.png)
and [issue 2](issues/issue2.png) as regression views. Seed 42 should have
interconnected places and recognizable countryside between them. The city
reference puts parkland, rounded trees, a small pavilion, water and a bridge
in front of a compact, varied skyline.

| Major step | Scope and acceptance check |
| --- | --- |
| 104b. Cloud face artifacts | Compare the remaining bright hooks and grazing bands with the issue views in motion. Check the density erosion and layer shape independently from lighting and the ocean beneath, and measure GPU time. |
| 105b. Industrial roof audit | Reproduce the reported red roof artifact at a fixed camera and during a cell transition. Check the annexes, skylights, shadow bias and ownership of roofs crossing cell boundaries. |
| 106b. Continuous terrain through LOD | Align actual paving and canopy coverage across streamed cells and far tiles. Fade canopy relief and reconcile edge heights without exposing skirts or a color ring. Capture the same descent through the warehouse seam and measure memory and uploads. |
| 107b. Tree LOD and waterfront crowns | Choose crown representation by projected size and distance to each stand across terrain levels. Keep the detailed close trees and dithered transition. Check tint and density between streamed trees and the far canopy under a measured foliage budget. |
| 108b. Grass coverage at ground and flight height | Add more grassland plant types, wear and wet margins. Match the meadow floor to the tuft palette and coverage through the 45 m fade. Check flicker, view angle, overdraw and parallax while walking and flying. |
| 109b. Regional land-use plan | Connect the suburban-fringe reserves to river and forest corridors, fields, parks and industrial belts. Concentrate development along transport and around towns. Verify the amount and continuity of open country through a full seed 42 metro flyover. |
| 110. Contour-aware country roads | Connect settlements with a small hierarchy of routes. Route collectors and lanes along suitable grades and choose actual crossings, junction angles and frontage. Reject duplicated links, acute fans and dead ends without destinations. Drive the lakeside and countryside network. |
| 111b. Street and block repair | Derive local streets from collectors and buildable plots, with coherent intersections and selected through connections. Leave parks, waterways and fields within the fabric, with short pedestrian links. Verify lane and sidewalk connectivity, driveability and geometry in the issue views. |
| 112. Shoreline and hillsides | Break long featureless banks into short ledges, rocky shelves, scree, inlets and planted pockets. Extend the same slope-aware cover between homes and along roads. Keep lake and terrain joins continuous at low flight height, and place clear access routes. |
| 113b. Fields and settlement edges | Fit irregular fields and pasture around the groves, industrial yards and suburban gardens. Keep crop rows readable on foot and cover consistent on approach. Match the layered woodland and clearings in the village reference. |
| 114b. Building forms and skyline | Concentrate tall towers in selected clusters. Measure storey counts and landmark spacing on seed 42. Add varied podiums, stepped masses, roofs, materials and heights to the broader mix of low-rise blocks, houses and industrial halls. |
| 115. Waterfront composition | Build a tree-lined public bank, a small pavilion, park paths and a bridge approach. Balance warm masonry, cool glass and vivid planting with open water and a skyline visible across it. Compare waterline, silhouettes and color with the city reference. |
| 116b. Performance and world verification | Target at least 100 FPS average at 1920 × 1080 on the RTX 3050 Laptop GPU on the live street pass, with p99 at or below 16.7 ms. Reduce the measured mesh and shadow costs. Measure the issue-view countryside flight, foliage and near-cloud passes, then repeat across seeds and regions. |

Run the same street route, seed, resolution and actor settings before and after
changes. Record the 55 and 47 FPS issue views separately from the benchmark.
Use low oblique and on-foot images for visual acceptance. Use map and flyover
views to verify continuity, road networks and land-use proportions.

## World LOD rebuild

Judge the result in motion, from the arrival of the first distant silhouette
to the street. Use the existing metro radii and population targets as the
baseline. Put more of the city’s layout into persistent regional data so
parks, water, built frontage and open land lead the composition at every
distance. The 256 m cell grid remains useful for jobs and simulation. The
rendered view can choose different partitions for the terrain, buildings,
vegetation and roads.

| Major step | Working outcome and acceptance check |
| --- | --- |
| 117b. Regional land cover | Extend the filtered park and hardscape map to neighbourhood parks, fields, waterways and wetlands. Hold their footprints and palette from 100 km through an approach on foot. |
| 118. Far tile replacement | Exercise the tile coverage handoff forwards and backwards while moving, hovering and turning quickly. Test partial uploads and camera reversals. Measure visual discontinuities and count the memory used by outgoing tiles while they overlap their replacements. |
| 119. City at long range | Represent the mass of each neighbourhood beyond the individual-building range. Use planned occupancy and roof heights to retain the skyline around planted or unbuilt areas. Verify the city reads on approach without suddenly gaining a wall of towers. |
| 120. Building LOD from shared silhouettes | Carry the same footprint and upper silhouette through block, building and facade detail. Phase in secondary buildings and materials by projected size. Keep ownership stable for warehouses and roofs crossing cell boundaries. |
| 121. Terrain transitions | Select resolution from projected terrain error and slope, with different thresholds on approach and departure. Stitch or morph adjacent boundaries and preserve ground cover and water elevation through the handoff. Retest the warehouse-side seam from the issue capture. |
| 122. Vegetation coverage | Preserve the outline and darkness of a grove from canopy colour through clusters and individual crowns. Choose tree detail by projected crown size. Compare a broadleaved waterfront, dense hillside and the grass at eye level. |
| 123. Continuous roads and water | Share the same road, park path and river geometry between the regional and local representations. Preserve their courses while changing width and surface detail. Drive and fly the same junctions and crossings, with the road network repairs in steps 110 and 111. |
| 124. Streaming under fast camera motion | Prioritise visible improvements by screen coverage and time until arrival. Use bounded lookahead and split uploads, with automatic fallback during rapid reversals, climbs and descents. Verify that a new region or slow worker cannot leave exposed ground. |
| 125. Temporal regression checks | Capture the same seed and camera path with repeated runs at fixed time of day. Track unmatched silhouettes, colour jumps, dropped coverage and the largest per-frame uploads. Include 10 km and 100 km stills as landmarks in the route. |
| 126. Appearance and performance | Compare the lake, village and waterfront with their references after the underlying LOD changes. Time a low countryside pass, approach at altitude and street route. Target 100 FPS on the RTX 3050 street benchmark and report the last kilometre of the descent separately. |

## 99. Watersheds, inland water and crossings

### 99c. Streamed river networks and wetlands

- Select stable outlets and share boundary samples so adjacent regions agree at
  their joins. Refine channels and banks locally from the coarse drainage graph.
- Build one river from headwaters through a valley to a lowland outlet, an
  outlet for the upland lake, and smaller wetland pockets. Use stable segment IDs and
  spatial indexing. Carve continuous beds into the same height query used by
  terrain and collision. Generate the channel surface with a downstream grade,
  width from catchment flow, and controlled bends. Reuse depth and reflectance
  cues from the ocean for water where appropriate. Give still lakes, flowing
  rivers and the coast distinct colour and movement.

### 99d. Crossings, floodplains and gameplay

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

### 101b. Regional weather and valley fog

- Layer cool aerial haze with low fog that pools near water and in sheltered
  valleys, dissolves into clear air above the tops, and varies over the day.
  Derive fog depth and extent from the landscape and weather. Keep roads and
  silhouettes readable in normal play and retain a reproducible inspection time.
- Drive the cloud renderer, sky reflections and ground shadows from shared
  weather. Blend the cumulus towards low overcast for quiet village views and
  sparse high streaks or broken clouds for warm field views. Use bounded
  sampling and the existing depth-aware half-resolution compositing. Tune
  shadow contrast across large meadows and keep water and sky reflections
  consistent with the lighting.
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
  Keep the existing GTX 1650 floor and use the RTX 3050 live street target
  in step 116. Keep availability and p99 on the low flight close to its measured
  baseline. Resolve regressions at the scale that caused them.
- Keep regional sampling bounded and deterministic. Cache expensive watershed
  and land-cover data once per region or tile; use coarse approximations beyond
  the detailed cells. Refine terrain where geometric error is visible and
  budget foliage, water and cloud detail by screen coverage. Verify adjacent
  tiles and LODs, secondary seeds, and the Debug and Release suites.
