# Style

## Direction
- **Feel:** a sunny US-coast town in the Charleston / Savannah / Galveston mould.
- **Downtown:** glass towers and brick blocks behind a gentle beach, on paved slab ground with
  parks.
- **Residential:** pastel clapboard Victorians with contrasting trim, bay windows, porches and
  shingle roofs.
- **Inland:** warehouses and industry, then farms with barns, crop fields, pasture and dirt
  tracks.
- **Wild land:** mixed broadleaf, live oak and pine forest on hills and a ridge. Palms near
  the shore.
- **Light:** bright sun, cumulus clouds of varied size and darkness, ACES tonemapping.
- **Taste:** what the user asked for is in [user-wishes.md](user-wishes.md).

## How the look is made
- **Materials:** a baked material array (one layer per `Material`, in `bake_material.frag`).
  - Vertex colour tints paint, clapboard, crops and fences.
  - uv is in metres, so textures keep their scale on any size of surface.
- **Crisp at a distance:**
  - Crop fields and farm tracks are draped on the LOD's own terrain triangles and clipped, so
    their borders stay sharp lines.
  - Painted mullions are box-filtered by pixel footprint (they aliased into speckle).
- **Cut-outs** (fences, leaf cards) are single quads patterned in the shader, dithered when
  finer than a pixel.
- **No visible tiling:**
  - Border noise is rotated or warped, else it shows axis-aligned patterns.
  - Rock mixes two scales and angles.
  - Each 4 m paving slab has its own tone.
- **Terrain layers** (`terrain.glsl`): grass, sand and dunes by height, rock by slope (and the
  4 m slope in uv.x, so far LODs keep their rock). Downtown slabs come from uv.y.
- **Windows:** interior-mapped, so rooms show depth without geometry.

## Known look issues
These are in [ROADMAP.md](ROADMAP.md).
