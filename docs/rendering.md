# Rendering

How the world is drawn and streamed, and why it is drawn that way.

## Renderer and streaming

### Renderer (kept small)
- **Lighting:**
  - Forward PBR with 2 shadow cascades, to 40 m and 320 m (trees past 40 m use medium-detail meshes
    for shadows, up to 270 m), so tree shadows reach well out (home flyover 61 fps, p99 26 ms).
  - A Preetham sky, an env cubemap and SH.
  - 4× MSAA and ACES tonemapping at an exposure of 0.85 (a moodier day), then a film grade
    (`tonemap.frag: grade`): the sky's blues desaturated 42 % and the foliage's greens 32 %,
    warm reds a touch richer (objects keep deep colours), a gentle S-curve, cool shadows and
    warm highlights and a vignette.
- **Materials:** a baked material array (`materials`), plus the leaf bake
  ([trees and plants](#trees-and-plants)).
- **Windows:** interior-mapped. Painted mullions are box-filtered.
- **Shadows:** the shadow pass uses a cheaper cut-out (alpha test is fill-bound there).
- **Sea:** nested grids follow the camera and read a copy of the scene depth. Near
  grids displace 104–196 m swells with 10–14 s periods. The distant surface fades flat.
  Short waves bend the normal, filtered along their direction on screen. At grazing
  angles the sky reflection broadens and follows the mean surface more closely. The
  sun glint uses Fresnel at the half vector and masks waves facing away. The CPU and
  GPU share the swell terms, so vessels pitch and roll with the same passing crests.
- **Sky and clouds:** come after the scene ([sky and clouds](#sky-and-clouds)).
- **Mission markers** (`markers`): additive light after the sea, depth-tested but not
  written. Built on the CPU each frame and pulled from a storage buffer.
- **Smoke and fire** (`fx/particles`, pure; `particle_pass`): camera-facing quads after the
  markers (both after the clouds while the camera is under the cloud base, before them above
  it: they stay near the ground), sorted back to front and blended premultiplied, so smoke covers what is behind it
  and fire (alpha 0) adds light. Round lumpy puffs, each turned by a seed. Smoke is lit by the
  sun on a sphere-ish normal plus the sky; both fade where they cut into the scene (soft
  particles on the sea's depth copy). Puffs rise, drift with the wind and grow; flames are
  short and shrink. Emission is by rate, so the frame rate does not change it (tested).
- **Actors:** people and moving cars are drawn skinned (`skinned`, `skin.glsl`). A moving car
  has a body, four road wheels, two hinged front doors and a steering wheel. A flat tyre's joint carries its sag and rolling radius in
  its bottom row (unused by an affine matrix; kept through the move into render space,
  tested): `skin.glsl` squashes the rubber below the hub deeper than that radius down to a
  fifth and bulges it out a little sideways, so the tyre lies flat on the road with the hub
  low in it. Within `kPlantNear` of the camera a car's body has its cabin and see-through
  glass (as parked cars at LOD 0), further dark glass and none.

## Levels of detail

The world uses three cell levels, numbered 0, 1 and 2. Level 0 is the most detailed.
Distances below are measured to the nearest point of each 256 m cell at ground level.

| Cell level | Ground range | Terrain grid | Typical model changes |
| --- | ---: | --- | --- |
| 0 | Within 250 m | 32 × 32 quads, 8 m pitch | Detailed façades, recessed windows, trim and kerbs. Grass, garden props and the full street and building meshes. |
| 1 | 250 m to 1 km | 16 × 16 quads, 16 m pitch | Simpler façades and flatter windows. Sidewalks stay, while road pieces merge and small ground detail drops out. |
| 2 | 1 km to 5 km | 8 × 8 quads, 32 m pitch | Simplified building shapes with painted window patterns where supported. Roads keep broad carriageways and omit sidewalks and kerbs. Trees use cheap solid crowns. |

Road pieces merge from 8 m at level 0 to 16 m at level 1 and 32 m at level 2. The boundaries
have 64 m of hysteresis when coarsening. Climbing more than 175 m above the surface shrinks
the rings. At 550 m the active ring fits within about 1.6 km and contains coarse cells.

### Per-model detail

- **Buildings:** façades choose details by building type. Close office windows can have
  recessed glass and modeled surrounds. A typical LOD 1 office keeps separate wall and
  glass surfaces, while LOD 2 paints windows on the wall. House dormers and attic windows
  can survive LOD 1 and disappear at LOD 2.
- **People:** the detailed mesh is selected within 15 m, with finer face and body
  geometry. Both variants use the same poses and skinning.
- **Cars and vegetation:** within 120 m, cars can show a cabin through the glass.
  Farther cars use opaque glass and simpler geometry. Trees switch detail at about
  100 m and 270 m. Instanced vegetation and cars use 64 m groups for culling. The
  coarsest cells drop parked cars and bushes, retaining distant trees.
- **Boats:** the hull uses the same waterline and profile across its three meshes,
  sampled more densely up close. Moored boats follow the cell levels. Moving boats
  use detailed geometry within 120 m, medium geometry to 350 m and coarse geometry
  beyond that.

### Far terrain and skyline

Far tiles extend coverage beyond the cell rings. They use 2 km and 8 km grids with
coarse forest, major roads and buildings. At high altitude two larger tile levels
extend coverage up to 1,000 km. Major routes are drawn with a minimum visible width
and neighbourhood connectors remain visible on the near far tiles. A megacity tile uses approximate blocks to suggest
the skyline before neighbourhood geometry streams in. Rows of low roofs separated
by lanes and parks fill the space around stepped towers. Irregularly spaced
quarters turn along different street angles, with curved local connectors between them. Roof density and tree cover
vary by district, with more canopy in suburbs. The `megacity-wide` view shows the footprint
and `megacity-skyline` shows the transition. Use `--lod-tint` to see cell
levels in red, green and blue.

### Streaming (`world`, `cell_meshes`)
- **First coverage:** an unstreamed megacity cell arrives at LOD 2 first, then refines
  to the locally required level. Existing far coverage dithers into the first cell mesh
  before the next LOD starts fading in. A built-up LOD 0 cell is about 15 MB on the CPU side.
- **Jobs:** cells are generated on worker threads. Uploads are spread over frames (4 MB per
  frame) and swapped in when complete.
- **GPU data:**
  - 32 B packed vertices (`vertex_pack`). uv stays float, since it is in metres.
  - One buffer per mesh: vertices, then uint32 indices.
- **LOD changes** dither over time (`lod_fade.glsl`) rather than popping. Only the new LOD
  casts into the shadow map meanwhile (shading itself rightly); the old one's walls and roofs
  may lie inside its cornices, balconies and roof boxes, so the fading-out mesh looks up its
  shadow 2.5 m further out along the normal (`uShadowSlack`): no dark flash on buildings.
- **Far ground** (`world::farTiles`, `farTerrain`): 32 × 32 terrain grids in 2 km tiles out
  to 20 km and 8 km tiles out to 60 km. A big tile draws itself or its 16 small ones.
  Megacity tiles carry coarse district silhouettes and ribbons of the planned highways and
  arterials clipped to the terrain. Smaller tiles add roads and buildings from the base
  town plan. Forest canopy and crop colours are baked into the terrain vertices, with
  simple crowns breaking up the canopy in near megacity tiles (view `megacity-skyline`).
  Far tiles are made on the cell workers, uploaded whole and drawn in the camera pass.
  `pbr.frag` masks far geometry on the cells that draw a mesh (`far_mask.hpp`: a 160-cell mask
  texture refilled each frame), not by distance. Nothing goes before what replaces it is
  in: a far tile stays till the cells (or tiles) over it are resident, and a cell past the
  range till the far tile under it is, so flying fast opens no ring of nothing (tested).
  The far plane is 70 km (more high up). The fog is unchanged: the far ranges fade into its
  haze. View `inland`.
- **Plants and parked cars** ride instancing per 64 m group, with their own distance LOD
  ([trees and plants](#trees-and-plants)). Parked cars are plant models: their instance tint is the paint,
  which `pbr.vert` skips on trim paint, glass, aluminium and rubber.

### Budget
- **Target:** a release flyover at ≥ 60 fps with p99 < 33 ms on the GTX 1650.
- **Window:** play and the flyover open at 1920×1080, shrunk (16:9) to fit a smaller
  display's usable area (`window_size.hpp`); shots stay 1280×720 so checkpoints compare.
- **Flyover profile** (seed 42, 1920×1080): home averages 56 fps at p99 28 ms. Megacity
  region 1 flies 65 km at 650 m/s and averages 79 fps at p99 19 ms, with 41 pending
  cells and 26 MiB of cell meshes at peak. Far tiles and GPU fades are outside that cell
  memory figure.

### On purpose
- **Reversed Z and camera-relative rendering** keep 70 km views precise.
- **The renderer is re-made for a new game** rather than taught to forget a world
  ([decisions](README.md#decisions)).

## How the look is made

- **Materials:** a baked material array (one layer per `Material`, in `bake_material.frag`).
  - Vertex colour tints paint, clapboard, crops and fences. Matte clapboard has rounded
    lips with grain and darker recesses under each overlap. Shingle courses have shaded
    overlaps and granular relief. Albedo, tangent normals and ambient occlusion come
    from the existing material bake.
  - Dirt tracks use compacted earth with dusty patches and raised gravel. The ruts'
    tint drifts along the track over a larger scale than the material repeat.
  - Asphalt has a warm charcoal binder, raised mineral aggregate and a matte finish.
    The road shader adds resurfaced stretches, cracks, repair seams and tyre tracks.
  - uv is in metres, so textures keep their scale on any size of surface.
  - Lines drawn in a shader (joints, mullions) are faded by their own axis's pixel footprint,
    so joints across a walk seen at a glancing angle do not vanish with those along it.
- **Crisp at a distance:**
  - Crop fields and farm tracks are draped on the LOD's own terrain triangles and clipped, so
    their borders stay sharp lines.
  - Crops (pbr.frag): only the plants take the crop's colour, the soil between stays brown.
    Past 15 m, seen low across the rows (their direction from the uv's screen derivatives),
    the plants hide the furrows and the field turns to its crop's colour; past 40 m the rows
    merge into it whatever the angle.
  - Painted mullions are box-filtered by pixel footprint (they aliased into speckle).
- **Cut-outs** (fences, leaf cards) are single quads patterned in the shader, dithered when
  finer than a pixel.
- **No visible tiling:**
  - Border noise is rotated or warped, else it shows axis-aligned patterns.
  - Rock multiplies two scales and angles (averaging them halved the cracks); the bake's
    blotches at three scales survive where the cracks have mipped away.
  - Each 4 m paving slab has its own tone.
- **Terrain layers** (`terrain.glsl`): grass, sand and dunes by height, rock by slope (and the
  4 m slope in uv.x, so far LODs keep their rock). Downtown slabs come from uv.y.
  - **Rock** is cool grey, not warm. The bake has no plates (they read as crazy paving):
    blotches, a few long fractures that wander and break off (ridges of warped noise, masked
    in patches), hairline cracks, pits. On top: strata a few metres thick and gullies down steep faces,
    darker the steeper, lichen, rubble on gentle peaks; outcrops end in a crisp broken edge
    against the grass. Grey scree fans lie on the slopes just below it (view `rock`).
  - **At a distance** the 2 m grass texture averages to flat colour, so larger scales take
    over by the pixel's footprint (its area, so ground seen at a slant keeps detail across):
    the grass texture again at 7.1 m and 23 m, turned, its contrast cubed (clumps and
    tussocks), and a mottle of noise octaves 0.8–25 m, each faded out near the footprint and
    the rest scaled up to keep the total contrast (`groundMottle`). Over tens of metres:
    dry patches and, in some areas, worn bare earth. Sand gets a fainter mottle. View
    `meadow`.
- **Windows:** interior-mapped, so rooms show depth without geometry.
- **Sheen:** glass and corrugated steel add a broad second sun lobe (roughness 0.3 and 0.55)
  beside their sharp one: wavy panes and ribs spread the sun into a gleam. With the sun at 56°
  a vertical facade gleams only for someone near it looking well up (the sun does not move).
- **Skin and cloth** (people; view `people-face` with `--lineup`):
  - Skin: light wraps past the terminator (red furthest: 0.5, green 0.25, blue 0.18), the sun
    shadow looked up there too; a sebum sheen (a second lobe, roughness 0.28); the baked
    layer is not smooth (soft bumps, pores, oilier patches varying its roughness).
  - Cloth, denim and flannel: baked creases (ridged folds round the limbs, bunched in places,
    darker in the folds, lighter on the ridges); a plain weave of 3 mm threads bumping the
    normal in pbr.frag (finer than the 4 mm bake texels), faded out by its screen footprint;
    a rim of light at grazing angles (fibres).
  - Hair strands (Cloth with `kHairStrand` in windowId): single hairs across each ribbon,
    darker at its edges; Kajiya-Kay highlights along the strand (its direction from the uv's
    screen derivatives), a faint white glint and a stronger tinted one shifted along it.
- **Cars** (`gen/car`, `car_body`; views `cars`, `vans`): a sedan (and the taxi), a coupe, an
  SUV, a van and a box van (pickModel: work lots get the vans).
  - Each body is one loft along the car (smooth normals): sections rounded at their corners,
    the ends rounded in plan, the glasshouse leaning in, its height folding down to the bonnet
    and boot. At LOD 0 the wheel arches lift the sections' undersides over the wheels with a
    flare round them; the underside is dark, so the arches show liners. Glass where a strip
    of side or roof lies between the pillars. About 1,900 triangles near, 360 at LOD 1.
  - A box van's box takes the paint (vivid colours, `pickPaint`) with a white stripe and
    chrome on every edge; its cab is white trim paint.
  - Paint (`pbr.frag`): a satin, slightly metallic base coat under a smooth clear coat, so the
    sun glints and the sky reflects sharply over the colour.
  - Body-coloured bumpers with a rubber strip; lamps are `Material::Lamp` lenses tinted
    white, red or amber (view `car-rear`); at night they glow in that colour.
  - **Interiors** (`gen/car_interior`, LOD 0): a lining (the loft again 3.5 cm in, facing in:
    dark door cards, a light headliner), carpet stepping up over the arches, cloth seats
    (tan in the sedan, greys elsewhere) with headrests, a rear bench and parcel shelf (vans: a
    bulkhead), a dashboard with a hood over two dials (`Material::Lamp`: a faint glow at
    night), a screen, a console and gear lever, a mirror, and a steering wheel (rim, three
    spokes, column) on the driver's side (+x, the left). About 1,500 triangles more.
  - **See-through glass:** LOD 0's windows are `Material::CarGlass`. `pbr.frag` sets its
    `gl_SampleMask` to two of the 4 MSAA samples, so the cabin and street behind show at
    half, in any order, with no sorting or blending; the resolve averages. Its own
    instancing part (`Only::Glass`), drawn with `pbr.frag` after the cut-outs, never with
    early depth tests (`pbr_solid.frag` does not mask). It casts no shadow, so the sun gets
    into the cabin. LOD 1 keeps dark opaque `Material::Glass`.
  - Registration plates front and back are `Material::Sign` quads drawn in `sign.glsl` (white,
    a black border, a digit, three letters, three digits in a 3 × 5 font, faded to grey where
    finer than a pixel). `pbr.vert` mixes a parked car's position into the seed, so each has
    its own.

## Building interiors

One active building at a time has an interior mesh fitted to its seeded exterior
footprint, tiers and floor heights. The open doorway cuts through the exterior
mesh. Interior wall openings line up with façade bays, giving outward views while
the outside continues to use the normal window material. Interior surfaces use
their own lighting, with ceiling fixtures and independent shading from sunlight.
Stairwells and atriums cut real openings in the floor slabs. Floors use baked
4 mm texels for wood grain, tile grout and concrete aggregate. Floor UVs follow
the building axes across slab pieces. The indoor lighting reads their normals and
occlusion.

## Trees and plants

The most fought-over part of the renderer: plants are where looks and frame time pull
hardest against each other.

### What is drawn
- **Models:** broadleaf, live oak and pine trees, plus bushes, palms and grass. They are
  instanced from a few models per kind (`gen/tree`, `bush`, `plants`, `plant_parts`). The
  instance tint and scale vary each tree. Up to 8 bushes pushed aside by a car lean
  (`bend.glsl`: found by their base, sheared more the higher up; `Instancing::setBends`).
- **Tree model LOD** uses horizontal camera distance, with 10 m of fade on each
  side of a boundary. The cell level limits the finest model it can draw.
  - **Within 102 m (LOD 0):** each crown cluster has a translucent 20-triangle shell
    with cut-out leaf cards around and through it. Palm fronds curve in four segments.
  - **102–270 m (LOD 1):** fewer translucent shells around dark cores. Pines use
    needle shells in four tiers.
  - **Beyond 270 m (LOD 2):** each tree has an opaque crown and three-sided trunk
    with 18 triangles in total. Coarse cells also use this mesh at shorter distances.
    The sparse canopy in gardens, streets and forest keeps the same tree positions.
- **Palms** keep billboards: one quad turned to the viewer plus a top quad, with impostors
  baked premultiplied.
- **Shells:** a shell's uv is in leaf cells, each face projected along its main axis
  (`foliage.glsl`, `bakedShell`).
- **Normals** are crown-shaped (they point away from the crown's centre) and never flipped,
  so a crown shades as one soft volume.
- **Placement:**
  - Trees keep 0.5 m off every building, the neighbouring cells' too. A tree that would reach
    a wall shrinks, and one that would fall under 0.45 scale is left out.
  - Scale is 0.7–1.15.
  - Forest keeps off roads, plots and farm tracks.

### Why it is drawn this way
- **Opaque and cut-out parts are split.** Each model mesh splits into an opaque part and a
  cut-out part (cards, moss, fronds). A `discard` anywhere in a shader makes the GPU shade
  hidden fragments too.
  - The opaque part draws first, with `pbr_solid.frag` and early depth tests, and is culled.
  - The cut-out part draws in two passes: depth alone (`pbr_depth.frag`), then shading under
    an equal depth test with depth writes off, so overlapping leaves are lit once per pixel,
    not once per layer.
  - `invariant gl_Position` keeps the two passes' depths identical.
- **Leaf patterns are baked:** once, into a 1024² texture array (`bake_leaves.frag`,
  `Materials::leaves`), instead of being looped per pixel. 1024 keeps leaves sharp within a
  metre or two. No closer LOD exists: up close, the texture is what blurs.
- **Cost:**
  - Near trees filling the screen cost 6–8 ms before the bake and the pre-pass, and 1–2 ms
    after. The pre-pass is the big part: without it, far cards cost 3×.
  - A dense forest seen from above is the expensive view (hillside: about 10 ms of plants at
    1280×720). Inside a grove with its understorey (`woods`) about 7 ms; the groves and
    stands of 41a–b left the flyover's plants at about 3.4 ms average, p99 15 ms.

### On purpose
- **No opaque lumps inside crowns:** a dark solid mass looked like balls from below. Inner
  shells are see-through; only far LOD cores are dark and opaque.

## Night (`daylight.hpp`, `daylight.glsl`)
- **The clock:** 7 min of day, then 2 min of night, faded over 25 s at dusk and dawn
  (`dayclock::at`). Play starts a minute into the day; `--time S` sets it, and shots keep it.
- **A simple dim, not night lighting:** the sun stays put. Everything lit by sun or sky (the
  scene, sky, sea, clouds, smoke) is scaled to 8 % and turned a moonlit blue by
  `nightLight` (linear in colour, so it works after fog and on premultiplied colour); the sun
  disc goes. One uniform block (binding 7, `Renderer::setDaylight`) carries it to every pass.
- **Glows are not dimmed:** lit windows double their light and car lamps glow in their lens
  colour (kept at 2.5: brighter, the tonemap turns red tail lights pink). They come on early
  in the dusk. Fog still covers them (the glow is fogged as a difference of two fogs).

## Sky and clouds

### How it works
- **Sky after the scene:** the sky pass fills only the pixels left at far depth (GEQUAL).
- **Clouds are a layer in the world** (1.2–2.5 km up), from a baked tiling coverage map that
  holds darkness and height. There are low puffs (about 1 km across) and big, wide towering
  clouds, the big ones commoner, some of them grey.
- **Their own pass:**
  - It runs over everything, after the sea.
  - Each ray is clipped to the layer and to the opaque depth, so the camera flies into and
    over them.
  - Nothing built reaches the cloud base, so the sea needs no depth of its own.
- **The march:**
  - Big steps through clear air.
  - Short steps (30 m, longer with distance) once inside a cloud, so the per-pixel jitter
    shows no coarse grain up close.
- **Half resolution** (`cloud_pass`):
  - The march writes colour and a depth limit at half size. Its step jitter is stratified
    across four quarters in each 2×2 group, permuted by a stable pixel hash. Nearby
    rays start with short steps and use less jitter inside the cloud layer.
  - `cloud_blur.frag` averages 3×3 half-size texels by their limits, so the jitter is smooth.
  - `cloud_up.frag` composites, weighting the four texels round a pixel by their depth, so
    edges stay sharp at buildings.
  - This costs about a third: inside a cloud 1.6 ms, from the ground 0.6 ms.
- **Far plane:** it grows with height (`Camera::far`, up to 50 km).
- **Cloud shadows** on the ground. **Env cubemap:** re-rendered every 0.5 s from the camera
  (the clouds move), with SH only on F5.
- **Shots** freeze the cloud clock.
