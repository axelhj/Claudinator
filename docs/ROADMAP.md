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
- **54 Surfaces** (done after 53b, before 53c): the plaza's concrete paving looks right;
  bring the rest up to it.
  - 54a **Sidewalks:** more detail: slab joints and tone per slab, kerb stones, wear and
    stains, grass in the cracks.
  - 54b **Roads:** more varied: patched and resurfaced stretches, worn wheel tracks, cracks,
    tone changing along a street and between streets.
  - 54c **Rocky ground:** hillside rock reads as a pale salt flat; give it rock's darker,
    broken look (strata, scree, shading by slope) at every distance.
- **53 A bigger world** (10 times wider each way; parts may split further once measured):
  - 53c **More towns:** the countryside gets several smaller towns and villages, linked to
    the town by highways and to each other by arterials; missions stay round the town. The
    mainland is all farmland now: give it wild land too (forest on hills and in the
    mountains, heath), farms round the towns. Far from the town, downtowns show only as
    ground on the far tiles: low impostors for distant towns. The M map shows the town's
    16 km only: it needs a world level.
  - 53d **Second island:** another island across a strait, with towns and countryside of its
    own.
  - 53e **The big bridge:** the highway crosses the strait on a long bridge (a tall
    cable-stayed main span with approach viaducts), drivable, with traffic, and on the map.
