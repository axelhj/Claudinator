# Roadmap

Known issues and the next steps, and not much else. When a step is done, its entry is deleted
and its article is updated (index: [README.md](README.md)). Lettered parts are steps of their
own, each at least about 11 min of work.

# Possible follow-up improvements

## Known issues
  - A few downtown offices stand on lots under 9 m across (seed 42 cell 0, 0; seed 7).
These issues currently sit outside the current roadmap.

- Compare far skyline density with the street view. Test how much additional
  low-rise coverage improves the aerial view at the current mesh budget.
- Recheck cloud filtering at flight altitude. The `megacity-wide` view still shows
  bands on some cloud faces.
- Check low-speed watercraft and aircraft camera motion near the edges of the
  enlarged regions. Walking and free-camera precision are covered by the new
  regression and provide a comparison for the vehicle paths.

# Next

### 1. Outstanding performance work


- Reduce megacity startup from 9.04 s toward 5.5 s. Profile world generation and far
  coverage separately, then time the first presented frame and check the first seconds of play.
- Bring rapid-descent p99 from 32.08 ms below 28 ms. Reproduce the queue spike on the
  descent route, then measure how mesh cost and uploads change through the last kilometre.
  Check road, canopy and skyline continuity before accepting any range changes.

### 2. Look and layout

1. Reproduce underside cloud artifacts at flight altitude and inspect the cloud composite.
2. Trace the stepped cliffs and the dark slabs in the named seed 42 and 43 views.
3. Check distant glass and compare both sides of building LOD fades by day and night.
4. Compare the wide and skyline views with closer views of the same districts. Improve
   low-rise coverage and preserve recognizable building shapes within the mesh budget.
5. Add distant ground coverage for buildings and forests and inspect cell transitions.
6. Improve office street connections and verify lot sizes across seeds.

**Look- and layout issues**:
  Fix issues regarding the following items:
  - Cloud undersides show artifacts when viewed up close from certain angles, some cliff bands
    look stepped, distant glass towers show per-pane noise, switching detail levels on a flyby dims
    night-time window-lights at night and turns towers dark due to shadow issues at daytime, in the
    fade-between-LOD:s moment.
  - Far megacity scenery still groups buildings into simplified blocks. Some suburbs
    remain sparse from the air (views `megacity-wide` and `megacity-skyline`) and some LOD-details don't even
    resemble the final shape of the layout/buildings which is only appropriate at the most extreme distance.
  - On lod-details that include no geometry, the ground texturing does not account for buildings and foliage
    on the texture. Built up and foliaged area (forests) must be darker than plain grasslands in low-LOD ground
    texture.
  - Dark vertical slabs appear in some views (seed 42, `city`, top left, and seed 43, `megacity-wide`,
    right of centre). Office neighbourhoods grow few streets.

### 3. Play

1. Share sign placements between rendering and collider generation. Verify car impacts.
2. Give boats more berth clearance and refine sailboat and open-top motorboat models.
3. Simulate mass, buoyancy and wave response. Check low-speed motion at region edges.
4. Verify each harbour motorboat can be driven and underway boats can be boarded from water.

**Sign posts:** sign posts have no colliders (cars pass through them).

**Boats/sailboats**: The sailboats lack some detail They don't get enough space each in their harbour; increase that and make them move with the waves using physical simulation (they must have mass). The motorboats are a different kind of boat with an open top, a small visor and a "drivers" posts with a wheel. They have a wooden floor on the inside. Each motorboat in the harbour is driveable. They also have more space. If a motorboat is caught up with on the sea, they can be hijacked.
