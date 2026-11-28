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

- **53h Graded roads:** roads drape over the ground, so a wide road on rough hillside leans
  (the router keeps off the roughest ground); level each road across, cutting and filling
  the ground beside it.
- **55 Hillsides** (`artifact.png`, seed 42 near -6244, 2006):
  - 55a **Heath without pink:** the heather tint turns dirt patches on the hills pink; heath
    should read as low, dull purple-brown scrub, never pink.
  - 55b **Hillside rock:** the rock reads as crazy paving (polygon plates with dark seams);
    a new rock texture (keep its variation in darkness).
- **56 Faster flying:** a second, much faster fly speed (crossing the bigger world).
- **53 A bigger world** (10 times wider each way; parts may split further once measured):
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
