# Roadmap

Known issues and the next steps, and nothing else. When a step is done, its entry is deleted
here and the article it touches is updated (index: [README.md](README.md)).

## Known issues
- **Roads:**
  - At some T-junctions a sidewalk runs across the mouth of the joining street.
  - Sidewalks have gaps at some edges.
  - There are about 10 cm gaps between road pieces' sides, now mostly under the banks.
- **Look:**
  - Ocean swells streak at grazing angles.
  - Asphalt looks navy in sun.
  - Green crop rows look like striped lawn.
  - Some cliff bands still look stepped.
  - Distant glass towers show per-pane noise.
  - The canopy shell reads as lumps from low angles.
- **Layout:** office neighbourhoods grow few streets.
- **Performance:** cell meshes would gain from early depth tests too (as trees did), but the
  fences in them discard. They'd need their own draw.

## Next
- **37 Porch collision:** the deck, the steps (risers under the player's 0.35 m step-up),
  posts and rails as static boxes in the cell's collider set. Only rails and posts block,
  and the deck is walkable. Test: a capsule walks up the steps onto the deck and is stopped
  by a rail. `--act` shot from the porch.
- **38 T-junction sidewalks:** cut a sidewalk where another road's mouth meets it, and close
  the gaps at strip edges (road tests plus a `crossing` shot).
- **19 Missions** (planned early, still ahead; a draft for the user to confirm):
  - 19a **Mission model** (pure): a mission is a list of objectives (go to a place, get into a
    car, deliver a car, reach before a timer, stop a target car, take down a target person).
    A state machine runs offered → active → passed / failed, with fail rules (timer, target
    escapes past 300 m, mission car wrecked, player down). Unit-tested.
  - 19b **Places:** deterministic mission spots per seed from the plan (plaza, a farmstead, a
    warehouse yard, a cul-de-sac, a house door), reachable by road. Tested.
  - 19c **Markers:** a world beacon at the current objective and at mission starts, and an
    arrow at the screen edge when it is off screen.
  - 19d **HUD:** objective text, a timer, and pass / fail banners (ImGui overlay).
  - 19e **Mission giver:** walk into a start marker and press E to accept. 3–5 missions per
    seed from templates. `--act mission` shot.
  - 19f **Drive objectives:** a checkpoint race along roads against a timer, and delivering a
    parked car to a place (failed if it is wrecked: crash kicks count as damage).
  - 19g **Chase objectives:** a traffic car flees (a flee mode for drivers) until it is
    stopped (tyres shot or rammed); a target person is taken down.
  - 19h **Progress:** finished missions are marked, and a new one is offered. Kept in memory
    per game, with no save file until asked.
