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
Playtest after step 45 (seed 42), grouped. Quick fixes first, the bigger world last.

- **48 Roads:**
  - 48a **Kerb gap at a wide T-junction:** a small gap in the kerb in the middle of the
    crossbar. Scans of seed 42's carriageways, sidewalks and kerb faces near wide junctions
    find none (and the pale lines across junction mouths are fixed), so it needs the place:
    a position or a shot from the playtest.
- **53 A bigger world** (10 times wider each way; parts may split further once measured):
  - 53c **More towns:** the countryside gets several smaller towns and villages, linked to
    the town by highways and to each other by arterials, each with its own farm belt
    (`wild.hpp`); missions stay round the town.
  - 53f **Distant towns:** far from the town, downtowns show only as ground on the far
    tiles: low impostors (blocks with painted windows) for distant towns.
  - 53g **World map:** the M map shows the town's 16 km only; give it a world level (zoom
    out) with the other towns, the highways and the second island.
  - 53d **Second island:** another island across a strait, with towns and countryside of its
    own.
  - 53e **The big bridge:** the highway crosses the strait on a long bridge (a tall
    cable-stayed main span with approach viaducts), drivable, with traffic, and on the map.
