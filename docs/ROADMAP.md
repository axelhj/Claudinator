# Roadmap

The only step list. How we work, the decisions and what is on purpose are in `docs/PLAN.md`;
details of finished steps are in git history (tags `stage-N`).

## Done
- **0–2** Build gate, PBR lighting (shadows, sky, SH, baked materials), cell streaming with LOD rings.
- **3–4** Buildings (office, high-rise, Victorian, barn, warehouse; facades at 3 LODs; showcase
  panel), interior-mapped windows.
- **5** Island terrain, ocean, reversed Z, 5 km range.
- **6, 6R** Neighbourhoods, ring road and arterials, road meshes, fences, farms; review fixes:
  grown streets, frontage plots, smaller villas, sheds, draped crop fields.
- **7, 7E** Polish (filtered mullions, wandering ring road, sidewalk corners); review fixes:
  downtown at half the scale, open field edges, neighbourhoods 600 m apart.
- **8** Vegetation: instanced trees, bushes and grass, gardens, forests, impostors, canopy shell.
- **9** Memory + smoothness: LOD dither fades, 32 B vertices, index buffers, uploads spread over
  frames. Flyover 155 fps, p99 23.6 ms, resident 80 MB.

## Known issues
- Plant drawing (leaf cards, LOD0 trees) makes the worst frames (GPU plants p99 17 ms).
- Ocean swells streak at grazing angles; asphalt looks navy in sun; green crop rows look like
  striped lawn; some cliff bands still look stepped; distant glass towers show per-pane noise;
  the canopy shell reads as lumps from low angles; office neighbourhoods grow few streets.

## Next (split into steps under 7 min when reached)
- **10+** Third person + Jolt (colliders near the player, character controller, orbit camera),
  animation (CC0 glTF character, GPU skinning), cars, heli / rooftops, clouds, missions.
