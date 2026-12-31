# town: a procedural coastal island town

A seeded open world built from scratch, with no engine: a sunny US-coast island town
(Charleston / Savannah / Galveston feel), streamed in 256 m cells with LOD. On top of it is a
third-person game: walking, driving, traffic, pedestrians and shooting, with missions.

| File | What it is |
|---|---|
| [AGENTS.md](AGENTS.md) | Project agent instructions |
| [Source index](CLAUDE.md#where-things-are) | Where to find each subsystem |
| [Test guide](tests/README.md) | Test presets and targeted checks |

## Tech stack
- Vulkan, SDL3, GLM, ImGui, doctest, Jolt; MSYS2 Clang and
  Ninja
- **No assets:** uses hash noise; buildings, plants, cars, people and sounds are all generated in code.

## Constraints

- **There are no visible grids**
  - Streets curve, branch and end in cul-de-sacs.
  - Only town centres have a grid feel (downtown and the small centres), loose and
    irregular, Nothing lines up with the cells. This is to give a "life-like" dynamic to the world.
- **Houses, other structures and nature:**
  - Are somewhat modest but with decent variation due to the parameterized floor plans and footprints. The engine loads chunks or cells of the world but the buildings are not aligned to those.
  - Some addresses have sheds and garages in the yards.
- **Neighbourhoods:**
  - These are small villages or cities with fenced plots, and a square with a civic building. I intended for more varied and sometimes more central placement of this but it remains to be adjusted.
- **Gameplay and missions:**
  - The game is third person with missions centered on A-to-B activities.
  - One percentage, and a trophy at 100 %.

Built with Claude Code & Codex.

## Gameplay

The gameplay features police forces, military forces at conflict, fighter and civilian aircrafts and various classes of vehicles with varied performance ranges, adaptive handling management and steering facilitation aswell as extensive destruction dynamics.

