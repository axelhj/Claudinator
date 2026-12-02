# Roadmap

Known issues and the next steps, and not much else. When a step is done, its entry is deleted
and its article is updated (index: [README.md](README.md)). Lettered parts are steps of their
own, each at least about 11 min of work.

# Possible follow-up improvements

- Check low-speed aircraft camera motion near the edges of the enlarged regions.
  Walking, free-camera motion and boat positions have precision regressions.

# Next

### 1. Outstanding performance work

- Reduce megacity startup from 9.04 s toward 5.5 s. Profile world generation and far
  coverage separately, then time the first presented frame and check the first seconds of play.
- Bring rapid-descent p99 from 32.08 ms below 28 ms. Reproduce the queue spike on the
  descent route, then measure how mesh cost and uploads change through the last kilometre.
  Check road, canopy and skyline continuity before accepting any range changes.

### 2. Look and layout

- Capture daytime and nighttime building LOD fades in motion and compare window
  brightness and shadow continuity across the switch.
- Compare wide and close views beyond the megacity core. Keep representative
  low-rise coverage within the far mesh budget and inspect the remaining small
  dark marks on the mountains in seed 42's city view.

### 3. Play

1. Share sign placements between rendering and collider generation. Verify car impacts.
2. Give boats more berth clearance and refine sailboat and open-top motorboat models.
3. Simulate mass, buoyancy and wave response. Check low-speed motion at region edges.
4. Verify each harbour motorboat can be driven and underway boats can be boarded from water.

**Sign posts:** sign posts have no colliders (cars pass through them).

**Boats/sailboats**: The sailboats lack some detail They don't get enough space each in their harbour; increase that and make them move with the waves using physical simulation (they must have mass). The motorboats are a different kind of boat with an open top, a small visor and a "drivers" posts with a wheel. They have a wooden floor on the inside. Each motorboat in the harbour is driveable. They also have more space. If a motorboat is caught up with on the sea, they can be hijacked.
