# Landscape overhaul learnings

## What survives a change of scale

The old far mesh decides paving from the borough type at terrain vertices.
Small parks are plot flags, so a borough can turn almost entirely grey the
moment that mesh takes over. The 32-quads-per-side grid on a 32 km tile can
also step straight over a park. Extending the draw distance of tree meshes
would leave both problems in place.

Park sites now originate in the regional plan. Local development, woodland
and distant colour can all read that footprint. A filtered land-cover map
can keep its shape even when the terrain below it is represented by very
large triangles. The criterion is a recognisable green opening in the same
place throughout an approach to the city.

## Terrain availability and terrain ownership are separate

The streamer already waits for replacement meshes before evicting an
outgoing far tile. While it waits, both levels can draw at the same place.
Their relative heights then determine what appears, and eviction exposes a
different surface in one frame. A coverage mask can choose one of the
available levels before the depth test, and the same mask must apply in the
depth and colour passes. During refinement, the coarser tile fills the
fraction of pixels that its loaded children have yet to claim.
The ownership masks use integer texels and nearest sampling. The park and
hardscape image uses filtered sampling because its coverage should average
over the area each pixel sees.

## Repeatable views have to use world distance

Cell LOD is chosen using distance to a cell and camera altitude. Neither
identifies where a park actually sits in a screenshot. The inspection
cameras aim at one procedural park from known slant ranges. The 100 km
view needs both terrain coverage at that range and a representation of the
urban area around the park. A green spot alone could also be ordinary
countryside.

## What the three park views reveal

At 1 km the park reads as a wooded meadow with development around its edge.
At 10 km the opening still separates the surrounding blocks. At 100 km
the cover image retains the green opening, while the city has mostly
flattened into hardscape and roads. The long-range city needs its own
height and occupancy representation. Increasing the saturation of the
park alone cannot establish that context.

## What a coverage fade can fix

The moving descent still exposes a large difference between detailed streets
and coarse building silhouettes. Choosing one tile per pixel removes the
competition between overlapping far tiles. A screen-door pattern during a
fade remains visible when the two surfaces have very different colours or
heights. Matching silhouettes, pavement coverage and the ground surface
before the handoff will reduce the amount of visible blending.

## What repeating the street run measures

The 60.76 ms frame from the first run did not recur on the same route.
Record both runs before attributing one spike to a streaming change.
Steady street performance is still below the 100 FPS target. The last
kilometre of the descent has a separate cost spike as more detailed
city meshes enter view and uploads rise.

## Forest silhouette and land cover need the same handoff

The streamed cells and far tiles used separate polygon crowns. Both were
visible on an approach. Baked side and overhead silhouettes keep the
individual trees recognisable, and filtering local woodland coverage into
the coarse terrain tint keeps slopes dark as individual trees disappear.
Unpremultiplying the baked normals by coverage preserves the same leaf
lighting at the edges of the silhouette.

## A steering tap and a swerve need separate measurements

At about 100 km/h an 83 ms tap moved the sedan 1.2 cm sideways in one
second. A 650 ms hold moved it 2.2 m in the same interval. The service
brakes stopped the five body types in 35.7–38.2 m. An early grip increase
also changed acceleration into a bump and made the coupe jump too far.
Applying the stronger longitudinal grip only during service braking
preserved the existing bump behaviour.

## Landing gear rays need to work from both camera and muzzle

The aircraft uses simulated spring contacts for its tyres, so its
physics body ray cannot hit them. The bullet and the camera aim query
the same posed wheel geometry, then compare the hit with the first
solid obstacle. Each tyre has its own pose for deflation. The chase
camera follows the roll centre at wing height so banks read around
the airframe.

## Starter equipment needs a physical display and a readable pose

The display and table colliders share the same dimensions, and the
pickup distance lets a standing player reach across the tabletop.
Weapons remain accessible when each table is approached from the front.
The held knife needs a pose that exposes the broad side of the blade in
the eye camera and extends it beyond the hand from the chase camera.

## Partitions and furniture need different wall clearances

The furniture setback left a gap wherever a partition stopped at the
same limit. The partition now reaches the interior face of the shell
and respects the reserved stair opening. Pitch and bracing identify
the open outbuildings as garages from the side.

## Airport markers work best at the entrance

The gate points drivers and pedestrians to a usable approach. The
minimap shows the nearest military gate using the mission marker
range, while the full map labels the military airport sites.

## Tables can belong to a location independently of the spawn

The starter tables are created when a new game spawns the player.
Military tables come from the airfield plan, so they are available on
any route into the base. Both use the same tabletop dimensions, pickup
reach and collision shape.

## Flame needs its own sound and a reaction over time

The shot event now plays a short hiss whose tail blends into the next
pulse. A direct hit makes the target flee, and burning accumulates damage
until the target falls. The minigun and flamethrower use distinct silhouettes
at the table and in the hand.

## Canopy coverage needs to reach rock and grass

The earlier forest tint coloured grass. Rock shading could erase forest
colour on densely wooded slopes at long range. The canopy now blends
over the complete ground surface. Cell terrain starts that blend as
the smallest tree impostors fade, with a shared coverage query for
the far tiles. This keeps tree placement and forest colour in agreement
while reducing both draw calls and full material shading in dense views.

## The helicopter chase offset stays level during a pitch change

The bank pivot used by fixed-wing aircraft also rotated the helicopter's
camera anchor. Keeping its chase offset upright passes the low-speed
regional-edge position check across a near-vertical pitch change.

## First-frame coverage and full streaming need separate checks

The first frame needs walkable ground nearby and a coarse view to the horizon.
Waiting for every visible tile at its target level added about 18 to 20 seconds
to the measured seed 42 starts. An outgoing tile can also be waiting for cells
whose requests start after the first frame. Startup now checks its own coverage
and lets ordinary streaming finish those transitions. Zero-budget prefetch
keeps finished jobs queued until the renderer is ready to receive them.

## Terrain fades need matching geometry at cell edges

The masks can partition pixels during the handoff, but a height difference
still exposes a step. Shared edge samples line up the nearest fallback and
each cell level. The interiors keep their wider grid spacing.
Road ribbons, fields and tracks need the same triangles to stay on the ground.
Dark canopy cover works at the underlying terrain height. Uploading the nearest
still-valid meshes first makes the same fallback useful when the camera reverses.
