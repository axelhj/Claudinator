# Roadmap

Known issues and the next steps, and nothing else. When a step is done, its entry is deleted
and its article is updated (index: [README.md](README.md)). Lettered parts are steps of their
own, each at least about 11 min of work.

## Known issues
- **Look:**
  - Ocean swells streak at grazing angles.
  - Asphalt looks navy in sun.
  - Green crop rows look like striped lawn.
  - Some cliff bands look stepped.
  - Distant glass towers show per-pane noise.
  - The canopy shell reads as lumps from low angles.
- **Layout:** office neighbourhoods grow few streets.
- **Performance:** cell meshes could use early depth tests (as trees do), but their fences
  discard and would need their own draw.

## Next
Playtest after step 45 (seed 42), grouped. In this order.

- **58 Ground fixes:**
  - 58b **Grass in a foundation:** one house's plinth stands above the ground but the
    terrain shows through its top (grass inside the house); the thin slab round it is fine.
- **59 Streaming at speed:** flying very fast, a ring of nothing opens thousands of metres
  ahead: cells loaded at one LOD are dropped before the LOD replacing them has loaded (seen
  turning back at speed). Keep drawing the old LOD till the new one is in.
- **53 A bigger world** (10 times wider each way; parts may split further once measured):
  - 53i **Highways to every town:** each town is reached by highway (now only the first
    links are); and less traffic in towns (their streets are busy as a city's).
  - 53f **Distant towns:** far from the town, downtowns show only as ground on the far
    tiles: low impostors (blocks with painted windows) for distant towns.
  - 53g **World map:** the M map shows the town's 16 km only; give it a world level (zoom
    out) with the other towns, the highways and the second island.
  - 53d **Second island:** another island across a strait, with towns and countryside of its
    own.
  - 53e **The big bridge:** the highway crosses the strait on a long bridge (a tall
    cable-stayed main span with approach viaducts), drivable, with traffic, and on the map.
- **57 Shadows** (after 53):
  - 57a **LOD switch shadows:** buildings still flash a dark shadow briefly as their LOD
    switches while flying (shorter than before the shadow slack).
  - 57b **Tree shadows:** tree shadows pop in quite near; cast them further out.
