# Roadmap

Known issues and the next steps, and nothing else. When a step is done, its entry is deleted
and its article is updated (index: [README.md](README.md)). Lettered parts are steps of their
own, each at least about 11 min of work.

## Known issues
- **Look:**
  - Some water reflections still streak at grazing angles.
  - Asphalt looks navy in sun.
  - Some cliff bands look stepped.
  - Distant glass towers show per-pane noise.
  - Far metro scenery still groups buildings into simplified blocks. Some suburbs
    remain sparse from the air (views `metro-wide` and `metro-skyline`).
  - Dark vertical slabs stand on the far horizon (seed 42, view `city`, top left): cliffs or a
    far-tile fault.
- **Layout:**
  - Office neighbourhoods grow few streets.
  - A few downtown offices stand on lots under 9 m across (seed 42 cell 0, 0; seed 7).
- **Performance:** cell meshes could use early depth tests (as trees do), but their fences
  discard and would need their own draw. The home flyover now reaches 61 fps. The
  last close-to-ground ring road pass averaged 44 fps, below the 60 fps target. The
  metro flyover averages 72 fps with a 20.73 ms p99 and occasional longer stalls.
  Seed 42's metro previously took 8.5 s to reach its first gameplay frame with the
  loading screen covering initial streaming. The target is 5.5 s.
- **Play:** sign posts have no colliders (cars pass through them).
