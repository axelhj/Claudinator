# Battle

Read [the docs index](docs/INDEX.md) when local docs are present. Preserve the original brief in `docs/project.md` and record revisions separately. Follow the user's plan and wait for approval before changing code. Treat feedback as discussion unless the user asks for action.

## Project structure

- Keep game rules and state in Lua. `lua/terrain.lua` allocates land and routes movement. `lua/relief.lua` provides heights, woodland boundaries and sight lines. `lua/contours.lua` draws these fields.
- `lua/battle.lua` settles simultaneous turns. `lua/command.lua` tracks reports and column orders. `lua/combat.lua` resolves fire and `lua/drones.lua` handles guidance and interception.
- Start aircraft changes in `lua/aircraft.lua`. It owns fixed-wing tuning, report eligibility, flight paths, costs and loss. Ground staff belong to the airbase. Draw and follow the aircraft using `Air.position`.
- `lua/supply.lua` owns the budget, inventories and works. `lua/territory.lua` tracks cells and victory.
- `lua/soldiers.lua` owns individual movement and casualty identity. `lua/markers.lua` chooses between individuals and group symbols based on screen spacing.
- `lua/main.lua` controls playback. `lua/map.lua` and `lua/view.lua` draw the top-down line diagram. Rendering must leave simulation state and randomness untouched.
- Keep `src/` focused on the C++20 Lua host, SDL3 drawing, input, audio and spectator camera. `tools/blast.cpp` writes the effects during the build. See [README.md](README.md) for dependencies and controls.

## Build and test

Run `cmake --preset debug && cmake --build --preset debug` to build with UBSan. Use `ctest --preset debug-fast` during development and `ctest --preset debug-full` before handoff. Check balance changes with `luajit tools/balance.lua 500`. Add regression cases under `tests/`. Smoke-test visual changes with `./build/debug/battle --turn 37 --frames 17 --shot build/map.bmp`.

Run an individual Lua rule test directly with `LUA_PATH='./lua/?.lua;;' luajit tests/aircraft.lua`. Use `luajit tools/scenes.lua 42` to find replay commands for the current rules. Playback tests discover their own turn numbers.

## Commits

Commit all changes made for each task before handing it back. Check the staged diff and verify the working tree afterward. Include the commit ID in the handoff.

## Communication

Answer each distinct question in a two-column table with the number and answer first, then the reasoning or decisions. Summarize changes, verification and outstanding work.
