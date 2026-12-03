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
boundary. Sidewalk paving extends into the nearby blocks in dense districts.
Planted parks and yards provide the city trees. Wild woodland starts
outside the built-up area.

Near the megacity core, small far tiles use the streets and building placements
from the streamed cells. Farther away, the small tiles keep the same borough
crossings and use simplified streets and blocks. At the broadest ranges, the
major roads and land colours carry the city outline.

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
shorter branch spacing and more secondary streets. Traffic sign posts use the
same placement and dimensions for rendering and collision.

Inspect borough connections with `--region 1 --view megacity-boundary`,
`megacity-skyline` or `megacity-wide`. Press C on the in-game map for the
megacity atlas. Zoom in to see the streets on both sides of a boundary.
Other road views include `graded`, `junctions`, `bulb`, `viaduct-under` and `bridge`.

## Marina

Wider berths give the sailboats and open motorboats clearance around the
pontoons. Nearby boats have mass and float on the same swell as the water.
Motorboats have an open cockpit with a wooden floor, windscreen and helm.
Use E near a berth to board. At sea, catch up to a moving motorboat and match
its speed and course, then press E to take the helm. E also steps off onto a
nearby pontoon at low speed.

Inspect with `--view marina`, `--view motorboat`, or `--view sailboat`.

The wide skyline view shows the low boroughs and the terrain behind them. [Wide skyline](checkpoints/91-skyline.png)

The home region has a mainland megacity and a second centre near the inland edge.

Inspect the player head from three angles with the `player-face` views. [Face capture](checkpoints/92a-player-face.png)

City side streets connect to neighbouring collectors when the terrain allows. Small villages retain turning circles.

Outlying industrial districts are served by highway spurs and a belt road. [Borough crossing](checkpoints/92c-borough.png)

Seeded site selection extends farmsteads, villages and town districts to the outer islands. [Seed 42 settlement map](checkpoints/93-settlements.png)

The motorboat planes bow-up under acceleration and can lift off wave crests.

Aircraft and motorboat engines follow their position and change pitch with power or speed.

Exterior boat cameras show the player seated at the helm.

The driving view clears the steering wheel. [Vehicle and house captures](checkpoints/94-vehicle-and-house.png)

Rudder inputs ease toward neutral in flight. Aerodynamic forces change aircraft heading and course independently of the view.
