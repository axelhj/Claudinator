# town: a procedural coastal island town

A seeded open world built from scratch, with no engine: a sunny US-coast island town
(Charleston / Savannah / Galveston feel), streamed in 256 m cells with LOD. On top of it is a
third-person game: walking, driving, traffic, pedestrians and shooting, with missions.

| File | What it is |
|---|---|
| [ROADMAP.md](ROADMAP.md) | Known issues and the next steps |
| [environment.md](environment.md) | About the look, generation, roads, buildings |
| [rendering.md](rendering.md) | Renderer, streaming, trees and plants, sky and clouds |
| [gameplay.md](gameplay.md) | Player, camera, physics, people, traffic and pedestrians |

## Tech stack
- OpenGL 4.6 core (glad2), SDL3, GLM, ImGui, doctest, Jolt; MSYS2 Clang and
  Ninja
- **No assets:** uses hash noise; buildings, plants, cars, people and sounds are all generated in code.

## Constraints

- **There are no visible grids**
  - Streets curve, branch and end in cul-de-sacs.
  - Only town centres have a grid feel (downtown and the small centres), loose and
    irregular, Nothing lines up with the cells. This is to give a "life-like" dynamic to the world.
- **Houses:**
  - Are somewhat modest but with decent variation due to the parameterized floor plans and footprints. The engine loads chunks or cells of the world but the buildings are not aligned to those.
  - Some addresses have sheds and garages in the yards.
- **Downtown:** Glass-clas high-rises and retro skyscrapers. The scale of this is large; probably too grande.
    In downtown, ground is paved and there are parks.
- **Neighbourhoods:**
  - These are small villages or cities with fenced plots, and a square with a civic building. I intended for more varied and sometimes more central placement of this but it remains to be adjusted.
- **Land, roads, ground, trees, travel and bridges:**
  - There are many fields, forests and slopes, hills and mountains appear and is textured.
- **Gameplay and missions:**
  - The game is third person with missions centered on A-to-B activities.
  - One percentage, and a trophy at 100 %.

Built with Claude Code.
