# Environment

Seeded, deterministic generation runs without GL and is unit-tested.
`--map out.png` writes three maps for the region selected by `--region N` (default 0).
`out.png` shows about 16 km across the town, `out-region.png` shows about 32 km,
and `out-world.png` covers the selected region's full bounds.

## Direction

- **Coast.** A sunny US coastal town in the Charleston, Savannah and
  Galveston mould, with palms by the shore.
- **Downtown.** Glass towers and brick blocks behind a gentle beach, with
  slab paving and parks.
- **Residential.** Pastel clapboard Victorians with contrasting trim, bay
  windows, porches and shingle roofs. Houses, sheds and barns have painted
  corner boards and close-up eave and gable trim.
- **Inland.** Warehouses give way to barns, crops, pasture and dirt tracks.
  Mixed broadleaf, live oak and pine forest covers hills and ridges.
- **Light.** Bright sun and varied cumulus clouds. See
  [the project's visual goals](README.md#what-the-user-wants).

## Generation

The [plan](../src/plan.cpp) ties together [terrain](../src/terrain.cpp),
[neighbourhoods](../src/neighbourhood.cpp), [road layout](../src/roads.cpp)
and [building placement](../src/layout.cpp). [Building generation](../src/gen/building.cpp)
turns seeded parameters into meshes. Cliff shelves have sloped treads. Building
foundations use finite terrain samples across valid footprints, and offices need a
building lot at least nine metres across.

City districts share collector crossings at their borders. The collectors have
sidewalks, join the neighbourhood streets and carry building lots up to the
boundary. Urban side streets can connect to adjacent collectors. Small villages
still use turning circles. Outlying industrial districts are served by highway
spurs and a belt road. Planted parks and yards provide the city trees.

Seeded site selection supplies farmsteads, villages and town districts on the
mainland and outer islands. Terrain and site availability leave stretches of
wilderness. The home region has a mainland megacity and another near the inland
edge. The catalogue reserves at most seven megacity sites across the world.
[Seed 42 settlement map](checkpoints/93-settlements.png)
The [city plan policy](../src/city_plan.hpp) controls building density, building
weights and the likelihood of neighbouring district styles.

Far tiles use the streamed building placements and simplify the buildings and
roads. At the broadest ranges, the major roads and land colours carry the city
outline.

## Mainland relief and colour

The metropolitan fringe reserves stretches of open country before boroughs
are laid out. These areas follow broad seeded variation and favour land
around steeper slopes. [Seed 42 metro atlas](checkpoints/109a-atlas.png).

Seeded groves occupy open ground in suburbs and industrial estates. Small
stands also follow the lower lakeside slopes, with gaps on steep ground and
clearance from the water. [Upland lake capture](checkpoints/113a-lake.png).

Open mainland ridges taper into lower foothills. Asymmetric slopes, bends and
saddles vary their width and elevation along the crest. Relief fades around
existing roads, rail, airfields and settlements so grades and foundations meet
their surroundings. Ground shading adds broad, irregular changes in grass and
stone colour. Exposed slopes carry more rock, with grass continuing onto gentler
high ground. A thin blue haze separates successive landforms above the coastal
fog layer.

Inspect seed 42 with `--view ridge-country` from the side of a highland basin
and `--view inland` from the coast towards the mainland.
[Ridge country](checkpoints/98-ridge-country.png) · [Inland](checkpoints/98-inland.png)

## Mainland drainage

`--seed 42 --map drainage.png --watersheds` draws a mainland drainage preview.
Narrow blue lines show accumulated runoff. Blue patches mark candidates for
inland lakes, grouped by spill elevation and filtered by size and depth. The
map is generated from a regional grid on demand. [Seed 42 preview](checkpoints/99a-watersheds.png)

The home region selects an upland lake below its basin's spill level. Near and
far terrain tiles clip the same water surface at 32 m samples. Shore colour
responds to water depth, and the surface reflects the sky with fine wind
ripples. The planner leaves established roads and districts clear. Use
`--seed 42 --view lake-country` to see the lake from its hillside.
[Upland lake](checkpoints/99b-lake.png)

## City skyline

The normal metro uses different tower proportions in downtown, midtown and
residential boroughs. Wider stretches of lofts and offices give the taller
buildings more space in the skyline. [Seed 42 skyline](checkpoints/114a-skyline.png).

## City algorithm showcase

`--showcase` selects a seeded layout for `--shot`. Oblique views look across
rolling terrain and winding roads. The highway preset joins 4,433 curved links
on seed 42. Farm lots use small barns and farmhouses. The industrial preset splits
its lots evenly between brick warehouses and shops. The airport preset has
15,007,876 short-airstrip sites on 420 m spacing across the large map. Cells
generate runways and aprons from their local site coordinates. The terrain is
graded around each runway and apron and blends back into the hills. The dirt
preset builds on about half the lots, using equal weights for every building
type and dirt for every road.

Run these commands from the repository root with the Release build. The two
industrial captures use the same seed and layout.

```bash
./build/release/town.exe --seed 42 --showcase highways --view showcase-highways --shot docs/checkpoints/97-highways.png
./build/release/town.exe --seed 42 --showcase farms --view showcase-farms --shot docs/checkpoints/97-farms.png
./build/release/town.exe --seed 42 --showcase industry --view showcase-industry --shot docs/checkpoints/97-industry.png
./build/release/town.exe --seed 42 --showcase industry --view showcase-shops --shot docs/checkpoints/97-shops.png
./build/release/town.exe --seed 42 --showcase airports --view showcase-airports --shot docs/checkpoints/97-airports.png
./build/release/town.exe --seed 42 --showcase dirt --view showcase-dirt --shot docs/checkpoints/97-dirt.png
```

[Highways](checkpoints/97-highways.png) · [Farms](checkpoints/97-farms.png) ·
[Industry](checkpoints/97-industry.png) · [Shop signs](checkpoints/97-shops.png) ·
## Houses and outbuildings

House partitions meet the inside face of the exterior walls and leave
clearance for the stairs. Open garages use pitched standing-seam roofs
and braced posts.

[Airports](checkpoints/97-airports.png) · [Dirt roads](checkpoints/97-dirt.png)

## Roads

Sidewalks and kerbs follow bends and join around intersections and turning circles.
On a side slope, the road surface can sit above the downhill ground because its grade
follows the uphill side. Banks blend that edge into the terrain. The city viaduct carries
traffic above local streets, and the strait bridge links the island to the mainland.

See [grading](../src/grade.cpp), [road meshes](../src/gen/road_mesh.cpp),
[junctions](../src/gen/road_corner.cpp), [viaduct geometry](../src/gen/viaduct.cpp),
and [bridge layout](../src/highway.cpp). Traffic lanes and pedestrian routes are built
from the road plan through the [lane graph](../src/traffic/lanes.hpp) and
[sidewalk graph](../src/crowd/sidewalks.hpp). Metro office neighbourhoods use
shorter branch spacing and more secondary streets. Each borough neighbourhood
can connect its collector to the wider network and retain local cul-de-sacs.
New connectors check their approach and junction angles and stay out of lake water.
Traffic sign posts use the
same placement and dimensions for rendering and collision.

Inspect borough connections with `--region 1 --view megacity-boundary`,
`megacity-skyline` or `megacity-wide`. Press C on the in-game map for the
megacity atlas. Zoom in to see the streets on both sides of a boundary.
Other road views include `graded`, `junctions`, `bulb`, `viaduct-under` and `bridge`.
The `player-face`, `player-face-left` and `player-face-right` views with
`--lineup` show the player model from three angles. [Face capture](checkpoints/92a-player-face.png)

## Marina

Wider berths give the sailboats and open motorboats clearance around the
pontoons. Nearby boats have mass and float on the same swell as the water.
Motorboats have an open cockpit with a wooden floor, windscreen and helm.
Use E near a berth to board. At sea, catch up to a moving motorboat and match
its speed and course, then press Shift+E to take the helm. E leaves the boat at
any speed and uses a nearby pontoon when docking. The motorboat planes bow-up
at speed and can lift off wave crests. Its engine revs with the throttle
and settles to idle when coasting.

Inspect with `--view marina`, `--view motorboat`, or `--view sailboat`.

## Vehicle cameras and sound

The helicopter chase camera keeps a level offset through steep pitch changes.
A roadside camera stays at its planted point as a slow aircraft drifts nearby.
Cockpit, side and chase views use precise positions near the region edges.
Aircraft and motorboat engines follow their position in stereo and get quieter
as the camera moves away.
