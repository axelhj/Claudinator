# Roads

Road meshes are built per cell from the plan's road polylines (`gen/road_mesh`,
`road_corner`, `road_parts.hpp`).

## How they are built
- **Polylines of straight segments.** Bends are mitred, so neighbouring strips meet on the
  bisector.
- **Height:** the highest ground within 4 m plus 0.12 m, taken at every vertex, so roads
  follow the land.
- **Stacked by rank:** ring 6 cm, arterial 4.5, collector 3, street 1.5. The higher road
  covers a junction. Junctions are shared vertices.
- **Sidewalks:**
  - Cut back from other carriageways and closed by rounded corner pieces at junctions.
  - Kerb faces where they meet the carriageway.
  - Painted lines stop at junctions.
- **Cul-de-sacs:**
  - A bulb of radius width/2 + 3.5 m with a sidewalk ring.
  - Bulbs and joint discs are fans in rings about 3 m apart, each vertex at road height, so
    they lie on slopes.
  - After the network is grown, a dead end whose bulb would reach another road either runs on
    and joins it or ends a point sooner (`settleDeadEnds`). Nothing is allowed to cross a
    road or turn back on itself.
- **Banks:** the outer edges slope down to the ground in a 1.6 m bank of terrain material
  (grass, or paving downtown), ending just under the ground. Under them is a skirt.
- **LOD:**
  - Pieces are re-cut at 8 / 16 / 32 m.
  - Coarse LODs lift a little against bulging terrain.
  - LOD 2 drops sidewalks and kerbs.

## On purpose
- **Banks instead of walls:** standing on the highest ground means a road sits up to half a
  metre above a slope. A vertical edge showed that as a wall.
- **Lane graph from the roads:** traffic drives on lanes built from these polylines
  ([npcs.md](npcs.md)).

## History
- **6:** road meshes.
- **7:** sidewalk corners and the wandering ring road.
- **34:** bulbs follow the ground, banks, dead ends settled. 125 of 422 bulbs on seed 42 had
  sat on or by a road.
