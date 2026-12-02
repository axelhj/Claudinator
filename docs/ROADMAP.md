# Roadmap

Known issues and the next steps, and not much else. When a step is done, its entry is deleted
and its article is updated (index: [README.md](README.md)). Lettered parts are steps of their
own, each at least about 11 min of work.

# Possible follow-up improvements

## Known issues
  - A few downtown offices stand on lots under 9 m across (seed 42 cell 0, 0; seed 7).
- **Performance:** cell meshes could use early depth tests (as trees do), but their fences
  discard and would need their own draw. The last close-to-ground ring road pass
  averaged 44 fps, below the 60 fps target. The home and megacity flyovers meet both
  frame-time targets (see [performance.md](performance.md)).
  Seed 42's megacity previously took 8.5 s to reach its first gameplay frame with the
  loading screen covering initial streaming. The target is 5.5 s.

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


**Find the street bottleneck.** Profile before changing draw distances or mesh detail.
The historical ring-road profile points to mesh drawing and vegetation, while the live
benchmark will show what traffic, pedestrians and physics add. Compare CPU frame work,
GPU passes, triangle counts and cell queues on the same route. If opaque cell geometry
dominates, test early depth rejection by drawing cut-out fences separately. Compare the
gain against the extra draw work. Check that fence silhouettes, shadows and close
building detail survive the change. Repeat the recorded street run after each change
so the effect can be measured. Record the worst frames and inspect what the camera was showing.

**Measure streaming separately.** Retest startup in seed 42's current megacity and measure
time to the first gameplay frame. The earlier reference was 8.5 seconds against a target
of 5.5 seconds. Separate time spent generating the plan, preparing cells and uploading
meshes where the timings allow it. Keep the existing flyover routes for streaming
comparisons and add rapid altitude changes to the streaming checks. Record frame spikes,
queue depth and peak resident mesh memory. Inspect whether roads, canopy and the skyline
remain continuous when detail levels change, especially during a descent into dense
districts.

**Evaluate adaptive detail after profiling.** Keep fixed settings as the comparison.
If sustained load warrants adapting detail, use rolling frame-time statistics to avoid
reacting to single stalls. Reduce costly high-detail ranges first, preserve roads, trees
and building silhouettes, and restore detail gradually after sustained headroom. Check
for visible switching from the road and during fast flight. Compare street-level visual
quality, average FPS and p99 with the fixed settings before deciding whether to keep
adaptive detail. Record the test conditions alongside results in [performance.md](performance.md)
so later runs can distinguish a change in rendering from differences in the route, hardware
or power state.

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
