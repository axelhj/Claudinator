# Roadmap

Known issues and the next steps, and nothing else. When a step is done, its entry is deleted
and its article is updated (index: [README.md](README.md)). Lettered parts are steps of their
own, each at least about 11 min of work.

## Known issues
- **Look:**
  - Cloud undersides show artifacts when viewed up close from certain angles.
  - Some cliff bands look stepped.
  - Distant glass towers show per-pane noise.
  - Far megacity scenery still groups buildings into simplified blocks. Some suburbs
    remain sparse from the air (views `megacity-wide` and `megacity-skyline`).
  - Dark vertical slabs appear in some views (seed 42, `city`, top left, and seed 43,
    `megacity-wide`, right of centre).
- **Layout:**
  - Office neighbourhoods grow few streets.
  - A few downtown offices stand on lots under 9 m across (seed 42 cell 0, 0; seed 7).
- **Performance:** cell meshes could use early depth tests (as trees do), but their fences
  discard and would need their own draw. The last close-to-ground ring road pass
  averaged 44 fps, below the 60 fps target. The home and megacity flyovers meet both
  frame-time targets (see [performance.md](performance.md)).
  Seed 42's megacity previously took 8.5 s to reach its first gameplay frame with the
  loading screen covering initial streaming. The target is 5.5 s.
- **Play:** sign posts have no colliders (cars pass through them).
