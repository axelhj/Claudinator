# Buildings

## Types
- **Office:** 2–5 storeys of curtain wall, ribbon windows or punched precast, with a lobby,
  a parapet and plant on the roof.
- **High-rise:** an optional podium, a tower of 1–3 setback tiers and a crown (spire,
  pyramid, stepped, mast or flat with plant).
- **Victorian:**
  - 1–3 storeys, sash windows with trim, bay windows and a turret on some.
  - A front, side or hip gable roof with dormers or an attic window, and a chimney.
  - Usually a porch.
- **Barn:** at farmsteads. Gable end to the street, sliding doors, a gambrel or gable roof.
- **Warehouse:** in industry. Corrugated steel with roll-up dock doors and an office annex.
- **Shed:** a garden shed or garage at the back of a yard.
- **Showcase panel:** `--building T --bseed N` puts any type on the plaza lot, and an ImGui
  panel rerolls it.

## How they are built
- **Params, then mesh:** `randomBuilding(type, seed, lot, front)` makes params, then
  `generateBuilding(m, params, lod)` builds the mesh. Each type has its own file.
- **Facades** (`facade`) repeat window modules per bay. The ground floor can have its own type
  (shops, a door), and so can the top floor (attic).
  - LOD 0: full window modules with reveals, frames and trim.
  - LOD 1: glass panes on a plain wall.
  - LOD 2: a painted facade.
- **Windows** are interior-mapped: a room shows behind the glass. Each pane's id holds its
  kind (home, office, shop or curtain wall) and a seed.
- **Pads:** the pad is the highest ground under the footprint, with a foundation skirt down
  to the ground.
- **Porches** (Victorian):
  - On the door bay, clear of bay windows and the turret.
  - A deck flush with the door's 3 cm threshold, and steps centred on the door.
  - Posts at the corners and either side of the steps, never in front of them; long spans
    split evenly.
  - Front and side rails with balusters (LOD 0), a beam, and a shingled lean-to roof under
    the main eaves.
- **Colliders:** one box round the main body. The porch is outside it and has no collider
  yet (see [ROADMAP.md](ROADMAP.md)).

## On purpose
- **Door threshold of 3 cm:** a door opening right at the floor put its recess floor in the
  foundation's top face, and the two flickered.

## History
- **3–4:** the building types, facades at 3 LODs, the showcase and interior windows.
- **6R:** smaller villas.
- **7E:** downtown at half the scale.
- **31:** trees keep off buildings ([trees.md](trees.md)).
- **36:** porches.
