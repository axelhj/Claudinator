# Roadmap

Known issues and the next steps, and not much else. When a step is done, its entry is deleted
and its article is updated (index: [README.md](README.md)). Lettered parts are steps of their
own, each at least about 11 min of work.

# Possible follow-up improvements

- Check low-speed aircraft camera motion near the edges of the enlarged regions.
  Walking, free-camera motion and boat positions have precision regressions.

# Next

### 1. Outstanding performance work

- Reduce megacity startup from 9.89 s toward 5.5 s. Profile world generation and far
  coverage separately, then time the first presented frame and check the first seconds of play.
- Bring rapid-descent p99 from 33.11 ms below 28 ms. Reproduce the queue spike on the
  descent route, then measure how mesh cost and uploads change through the last kilometre.
  Check road, canopy and skyline continuity before accepting any range changes.

### 2. Look and layout

- Connect adjoining city boroughs into one built-up area. Identify the grassy
  and wooded gaps in the seed 42 and 43 city views and trace them to district
  boundaries, street coverage, lot placement or far rendering.
- Extend local streets and building lots across borough boundaries and connect
  them to adjoining streets. Use highways where they serve the network, with
  local crossings or frontage streets where needed.
- Keep wooded land inside city parks. Keep countryside and forest between
  separate towns and outlying neighbourhoods.
- Inspect the same borough boundaries at street level, in `megacity-wide`
  and in `megacity-skyline`. Compare the overview map and all detail levels
  for continuous development across each boundary.

- Capture daytime and nighttime building LOD fades in motion and compare window
  brightness and shadow continuity across the switch.
- Compare wide and close views beyond the megacity core. Keep representative
  low-rise coverage within the far mesh budget and inspect the remaining small
  dark marks on the mountains in seed 42's city view.
